import ctypes
import sys
import subprocess
import wave
import numpy as np
import matplotlib
import matplotlib.pyplot as plt
from pathlib import Path

"""
if __name__ == "__main__":
    N = int(sys.argv[1]) if len(sys.argv) > 1 else 32765

    # ---- 生成 int16 正弦采样 ----
    idx = np.arange(N, dtype=np.int16)
    # x 轴：采样索引转 int16
    x = idx.astype(np.int16)
    # y 轴：sin 缩放到 int16 幅度范围
    y = (np.sin(2 * np.pi * idx / N) * 32767).astype(np.int16)
    # ---- 拷到 ctypes 缓冲区并 ----
    buf = (ctypes.c_int16 * N)(*y.tolist())
    change_vol = load_change_vol_func("./libgain.so")

    volume_argv = float(sys.argv[2]) if len(sys.argv) > 2 else 100
    if volume_argv < 0: volume_argv = 0
    if volume_argv > 100: volume_argv = 100

    for volume in range(volume_argv, 0, -10):
        # 调用 C 改音量
        change_vol(ctypes.cast(buf, ctypes.c_void_p), N, volume)

        y_out = np.ctypeslib.as_array(buf).copy()

        # ---- 散点图对比 ----
        draw_graphs(
                [
                    (x, y, "original"),
                    (x, y_out, f"after change_vol(volume={volume})"),
                    ],
                kind="scatter",
                s=3,
                title=f"int16 sine scatter (N={N}, volume={volume})",
                xlabel="sample index (int16)",
                ylabel="amplitude (int16)",
                # ylim=(-32768, 32767),
                ylim=(-40000, 40000),
                save=f"scatter_volume_{volume}.png",
                show=False,
                )
        print(f"saved: scatter_volume_{volume}.png")

"""

def draw_graphs(series, *, kind="line", s=6, title=None, xlabel="x", ylabel="y",
                grid=True, figsize=(10, 4), xlim=None, ylim=None,
                save=None, show=True):
    """
    series 支持：
      [(x, y), ...] / [(x, y, label), ...] / {"label": (x, y), ...}
    kind: "line" | "scatter" | "stem"
    """
    if isinstance(series, dict):
        items = [(label, xy[0], xy[1]) for label, xy in series.items()]
    else:
        items = []
        for i, t in enumerate(series):
            if len(t) == 2:
                items.append((f"series {i}", t[0], t[1]))
            elif len(t) == 3:
                items.append((t[2], t[0], t[1]))
            else:
                raise ValueError("元素必须是 (x, y) 或 (x, y, label)")

    fig, ax = plt.subplots(figsize=figsize)
    for label, x, y in items:
        if kind == "scatter":
            ax.scatter(x, y, s=s, label=label)
        elif kind == "stem":
            ax.stem(x, y, label=label)
        else:
            ax.plot(x, y, label=label)

    ax.set_xlabel(xlabel)
    ax.set_ylabel(ylabel)
    if title:
        ax.set_title(title)
    if grid:
        ax.grid(True, alpha=0.3)
    if xlim:
        ax.set_xlim(xlim)
    if ylim:
        ax.set_ylim(ylim)
    if len(items) > 1:
        ax.legend()
    fig.tight_layout()
    if save:
        fig.savefig(save, dpi=150)
    if show:
        plt.show()
    return fig, ax


def load_change_vol_func(path="./libgain.so"):
    lib = ctypes.CDLL(path)
    fn = getattr(lib, "change_vol", None)
    if fn is None:
        raise AttributeError("libgain.so 中找不到 change_vol")
    # 用 c_void_p，C 端无论声明成 int16_t* 还是 uint8_t* 都能传
    fn.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_float]
    fn.restype = ctypes.c_int
    return fn

def decode_audio_s16le(path, start=0.0, duration=None, sr=None, channels=1):
    cmd = ["ffmpeg", "-v", "error", "-i", path]
    if start:
        cmd += ["-ss", str(start)]
    if duration:
        cmd += ["-t", str(duration)]
    cmd += ["-f", "s16le", "-acodec", "pcm_s16le", "-ac", str(channels)]
    if sr:
        cmd += ["-ar", str(sr)]
    cmd += ["-"]
    raw = subprocess.run(cmd, capture_output=True, check=True).stdout
    return np.frombuffer(raw, dtype="<i2")

if __name__ == "__main__":
    audio_path = sys.argv[1] if len(sys.argv) > 1 else "output.wav"
    start      = float(sys.argv[2]) if len(sys.argv) > 2 else 10.0   # 秒
    gain       = float(sys.argv[3]) if len(sys.argv) > 3 else 90
    N          = int(sys.argv[4])   if len(sys.argv) > 4 else 300   # 画多少点

    # 只取一小段，足够画散点
    y = decode_audio_s16le(audio_path, start=start, duration=N / 44100.0,
                           sr=44100, channels=1)[:N]
    if y.size == 0:
        raise RuntimeError("解码结果为空，检查文件路径/时间点")

    x = np.arange(y.size, dtype=np.int32).astype(np.int16)

    # 调 C 改音量
    y_i16 = np.array(y, dtype=np.uint16, copy=True)
    buf = np.ctypeslib.as_ctypes(y_i16.view(np.int8))   # 共享 y_i16 内存
    change_vol = load_change_vol_func("./libgain.so")
    retval = change_vol(buf, y_i16.size * 2, gain)
    y_out = np.ctypeslib.as_array(buf).copy().view(np.int16)

    # 0x-1: uniformed, 0x-0: specific, 0x1-: no_clamp
    save_prefix = "spec"
    if (retval & 1):
        save_prefix = "uniform"
    if (retval & (1 << 1)):
        save_prefix += "_clamp"

    # 画散点对比
    ymax = max(np.abs(y).max(), np.abs(y_out).max(), 1)
    draw_graphs(
        [(x, y, "original"), (x, y_out, f"gain={gain}")],
        kind="scatter", s=12,
        title=f"{Path(audio_path).name} @ {start:.2f}s, gain={gain}",
        xlabel="sample index (int16)",
        ylabel="amplitude (int16)",
        ylim=(-40000, 40000) if gain != 1 else (-ymax, ymax),  # 放大时固定满幅看削波
        save=f"{save_prefix}_scatter_{Path(audio_path).stem}_{start:.2f}_{gain}.png",
        show=True,
    )
    print("saved")

