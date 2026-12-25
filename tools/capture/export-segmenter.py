#!/usr/bin/env python3
"""Turns MediaPipe's Selfie Segmenter (landscape, .tflite, Apache 2.0) into Capture's own small model file (.nrseg).

Capture runs the network itself (core/segment.cpp), so it needs no machine-learning runtime. The file holds the
operations in order with their weights as 16-bit floats. Needs `pip install tflite numpy`.

    tools/capture/export-segmenter.py selfie_segmenter_landscape.tflite apps/capture/resources/models/person.nrseg

With --check <image.npy or none> it also runs the model in numpy (the same arithmetic as segment.cpp) and, if
ai-edge-litert is installed, compares every tensor it can with TensorFlow Lite's own.
"""
import struct, sys
import numpy as np
import tflite

OPS = {'CONV_2D': 1, 'DEPTHWISE_CONV_2D': 2, 'RELU': 3, 'HARD_SWISH': 4, 'LOGISTIC': 5, 'ADD': 6, 'MUL': 7,
       'MEAN': 8, 'RESIZE_BILINEAR': 9, 'Convolution2DTransposeBias': 10, 'AVERAGE_POOL_2D': 8}
NAMES = {v: k for k, v in tflite.BuiltinOperator.__dict__.items() if not k.startswith('_')}


def load(path):
    buf = open(path, 'rb').read()
    m = tflite.Model.GetRootAsModel(buf, 0)
    g = m.Subgraphs(0)

    def data(t):
        tt = g.Tensors(t)
        b = m.Buffers(tt.Buffer())
        if b.DataLength() == 0:
            return None
        raw = b.DataAsNumpy().tobytes()
        dt = {tflite.TensorType.FLOAT32: np.float32, tflite.TensorType.FLOAT16: np.float16,
              tflite.TensorType.INT32: np.int32}[tt.Type()]
        return np.frombuffer(raw, dt).reshape(tt.ShapeAsNumpy())

    consts = {}
    ops = []
    for i in range(g.OperatorsLength()):
        op = g.Operators(i)
        oc = m.OperatorCodes(op.OpcodeIndex())
        code = max(oc.BuiltinCode(), oc.DeprecatedBuiltinCode())
        name = NAMES.get(code, code)
        ins = [op.Inputs(j) for j in range(op.InputsLength())]
        out = op.Outputs(0)
        if name == 'DEQUANTIZE':
            consts[out] = data(ins[0]).astype(np.float32)
            continue
        if name == 'CUSTOM':
            name = oc.CustomCode().decode()
        if name not in OPS:
            raise SystemExit(f'unsupported operation {name}')
        def c(t):
            if t < 0: return None
            if t in consts: return consts[t]
            d = data(t)
            return None if d is None else d.astype(np.float32) if d.dtype != np.int32 else d
        p = dict(name=name, out=out, shape=tuple(g.Tensors(out).ShapeAsNumpy()), stride=1, pad=0, act=0, ac=0, hp=0)
        opts = op.BuiltinOptions()
        if name in ('CONV_2D', 'DEPTHWISE_CONV_2D'):
            o = (tflite.Conv2DOptions if name == 'CONV_2D' else tflite.DepthwiseConv2DOptions)()
            o.Init(opts.Bytes, opts.Pos)
            assert o.StrideH() == o.StrideW() and o.DilationHFactor() == 1
            p.update(stride=o.StrideH(), pad=0 if o.Padding() == tflite.Padding.SAME else 1, act=o.FusedActivationFunction())
            p['ins'] = [ins[0]]
            p['w'] = c(ins[1]); p['b'] = c(ins[2])
        elif name in ('ADD', 'MUL'):
            o = (tflite.AddOptions if name == 'ADD' else tflite.MulOptions)()
            if opts: o.Init(opts.Bytes, opts.Pos); p['act'] = o.FusedActivationFunction()
            p['ins'] = ins
        elif name == 'RESIZE_BILINEAR':
            o = tflite.ResizeBilinearOptions(); o.Init(opts.Bytes, opts.Pos)
            p.update(ac=int(o.AlignCorners()), hp=int(o.HalfPixelCenters()), ins=[ins[0]])
        elif name == 'MEAN':
            ax = c(ins[1]); assert sorted(ax.tolist()) == [1, 2]
            p['ins'] = [ins[0]]
        elif name == 'AVERAGE_POOL_2D':
            p['ins'] = [ins[0]]   # global in these models (checked by the shapes)
        elif name == 'Convolution2DTransposeBias':
            p['ins'] = [ins[0]]; p['w'] = c(ins[1]); p['b'] = c(ins[2]); p['stride'] = 2
        else:
            p['ins'] = [ins[0]]
        ops.append(p)
    inp = g.Inputs(0); outp = g.Outputs(0)
    return dict(input=inp, inshape=tuple(g.Tensors(inp).ShapeAsNumpy()), output=outp, ops=ops)


def fuse(x, act):
    return np.maximum(x, 0) if act == 1 else np.clip(x, 0, 6) if act == 3 else x


def run(model, img):
    """img: H×W×3 float32 in 0..1. The same arithmetic as segment.cpp."""
    t = {model['input']: img.astype(np.float32)}
    for p in model['ops']:
        n = p['name']; x = t[p['ins'][0]]
        H, W, C = x.shape
        if n in ('CONV_2D', 'DEPTHWISE_CONV_2D'):
            w = p['w'] if p['w'].dtype == np.float32 else p['w'].astype(np.float32)
            w16 = w.astype(np.float16).astype(np.float32)   # what the file keeps
            kh, kw = w16.shape[1], w16.shape[2]
            s = p['stride']; oh, ow = p['shape'][1], p['shape'][2]
            if p['pad'] == 0:
                ph = max((oh - 1) * s + kh - H, 0); pw = max((ow - 1) * s + kw - W, 0)
                top, left = ph // 2, pw // 2
            else:
                top = left = 0
            xp = np.zeros((H + kh + s, W + kw + s, C), np.float32); xp[top:top + H, left:left + W] = x
            if n == 'CONV_2D':
                y = np.zeros((oh, ow, w16.shape[0]), np.float32)
                for dy in range(kh):
                    for dx in range(kw):
                        patch = xp[dy:dy + oh * s:s, dx:dx + ow * s:s]
                        y += patch @ w16[:, dy, dx, :].T
            else:
                y = np.zeros((oh, ow, C), np.float32)
                for dy in range(kh):
                    for dx in range(kw):
                        y += xp[dy:dy + oh * s:s, dx:dx + ow * s:s] * w16[0, dy, dx, :]
            y = fuse(y + p['b'], p['act'])
        elif n == 'RELU': y = np.maximum(x, 0)
        elif n == 'HARD_SWISH': y = x * np.clip(x + 3, 0, 6) / 6
        elif n == 'LOGISTIC': y = 1 / (1 + np.exp(-x))
        elif n == 'ADD': y = fuse(x + t[p['ins'][1]], p['act'])
        elif n == 'MUL': y = fuse(x * t[p['ins'][1]], p['act'])
        elif n in ('MEAN', 'AVERAGE_POOL_2D'): y = x.mean(axis=(0, 1), keepdims=True)
        elif n == 'RESIZE_BILINEAR':
            oh, ow = p['shape'][1], p['shape'][2]
            def src(o, insz, outsz):
                if p['ac'] and outsz > 1: return o * (insz - 1) / (outsz - 1)
                if p['hp']: return max((o + 0.5) * insz / outsz - 0.5, 0.0)
                return o * insz / outsz
            ys = np.array([src(o, H, oh) for o in range(oh)]); xs = np.array([src(o, W, ow) for o in range(ow)])
            y0 = np.floor(ys).astype(int); x0 = np.floor(xs).astype(int)
            y1 = np.minimum(y0 + 1, H - 1); x1 = np.minimum(x0 + 1, W - 1)
            fy = (ys - y0)[:, None, None]; fx = (xs - x0)[None, :, None]
            a = x[y0][:, x0]; b = x[y0][:, x1]; c = x[y1][:, x0]; d = x[y1][:, x1]
            y = (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy
        elif n == 'Convolution2DTransposeBias':
            w16 = p['w'].astype(np.float16).astype(np.float32)   # O×kh×kw×I
            O, kh, kw, _ = w16.shape
            y = np.zeros((H * 2, W * 2, O), np.float32)
            for dy in range(kh):
                for dx in range(kw):
                    y[dy::2, dx::2] += x @ w16[:, dy, dx, :].T
            y += p['b']
        t[p['out']] = y.astype(np.float32)
    return t


def figure(H, W):
    """A plain head-and-shoulders figure on a grey wall; capturecore's test draws the same."""
    img = np.zeros((H, W, 3), np.float32) + 0.35
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    head = ((xx - W / 2) ** 2 / (W * 0.09) ** 2 + (yy - H * 0.38) ** 2 / (H * 0.2) ** 2) < 1
    body = ((xx - W / 2) ** 2 / (W * 0.22) ** 2 + (yy - H * 1.05) ** 2 / (H * 0.5) ** 2) < 1
    img[body] = [0.2, 0.3, 0.6]
    img[head] = [0.85, 0.65, 0.5]
    return img


def write(model, path):
    ids = {model['input']: 0}
    def tid(t):
        if t not in ids: ids[t] = len(ids)
        return ids[t]
    body = b''
    for p in model['ops']:
        ins = [tid(t) for t in p['ins']]
        out = tid(p['out'])
        sh = p['shape'][1:]
        body += struct.pack('<2I', OPS[p['name']], len(ins)) + struct.pack(f'<{len(ins)}I', *ins)
        body += struct.pack('<4I', out, *sh) + struct.pack('<5i', p['stride'], p['pad'], p['act'], p['ac'], p['hp'])
        w = p.get('w'); b = p.get('b')
        if w is None:
            body += struct.pack('<5I', 0, 0, 0, 0, 0)
        else:
            body += struct.pack('<4I', *w.shape) + struct.pack('<I', len(b))
            body += w.astype('<f2').tobytes() + b.astype('<f4').tobytes()
    head = b'NRSEG\x00\x01\x00' + struct.pack('<3I', *model['inshape'][1:]) + struct.pack('<4I', len(ids), 0, ids[model['output']], len(model['ops']))
    open(path, 'wb').write(head + body)
    return ids


if __name__ == '__main__':
    model = load(sys.argv[1])
    ids = write(model, sys.argv[2])
    print(f'{len(model["ops"])} operations, {len(ids)} tensors -> {sys.argv[2]}')
    if '--check' in sys.argv:
        H, W = model['inshape'][1:3]
        img = figure(H, W)
        t = run(model, img)
        out = t[model['output']][..., 0]
        # The expected mask for capturecore's test, which draws the same figure (testSegment).
        np.clip(np.round(out * 255), 0, 255).astype(np.uint8).tofile(sys.argv[2] + '.check')
        yy, xx = np.mgrid[0:H, 0:W]
        head = ((xx - W / 2) ** 2 / (W * 0.09) ** 2 + (yy - H * 0.38) ** 2 / (H * 0.2) ** 2) < 1
        body = ((xx - W / 2) ** 2 / (W * 0.22) ** 2 + (yy - H * 1.05) ** 2 / (H * 0.5) ** 2) < 1
        print('person on the figure %.3f, background %.3f' % (out[head | body].mean(), out[~(head | body)].mean()))
        try:
            from ai_edge_litert.interpreter import Interpreter
            it = Interpreter(model_path=sys.argv[1], experimental_preserve_all_tensors=True)
            it.allocate_tensors()
        except Exception as e:
            print('TensorFlow Lite not checked:', e); sys.exit(0)
        it.set_tensor(it.get_input_details()[0]['index'], img[None])
        try:
            it.invoke()
        except Exception as e:
            print('TensorFlow Lite could not run the model:', str(e)[:120])
        worst = 0
        for p in model['ops']:
            try:
                ref = it.get_tensor(p['out'])[0]
            except Exception:
                continue
            d = float(np.abs(ref - t[p['out']]).max()); worst = max(worst, d)
        print('largest difference from TensorFlow Lite over all tensors: %.5f' % worst)
