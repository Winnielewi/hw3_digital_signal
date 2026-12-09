"""Read two WAV files and show their STFT spectrograms.

Usage in your Python code:
    plot_stft_comparison(original_path, filtered_path)

Dependencies: numpy scipy matplotlib
"""
from pathlib import Path
import subprocess
import numpy as np
from scipy.io import wavfile
from scipy.signal import stft
import matplotlib.pyplot as plt


ROOT = Path(__file__).resolve().parent
input_path = ROOT / "input.wav"
output_path = ROOT / "output.wav"
exe_path = ROOT/ "DSP_HW3.exe"




def read_audio(path):
    """將 PCM 轉成滿刻度約為 ±1 的浮點數，雙聲道取左聲道。"""
    fs, data = wavfile.read(path)
    if data.size == 0:
        raise ValueError(f"音檔沒有取樣資料：{path}")
    if data.ndim == 2:
        data = data[:, 0]  # 取左聲道，避免左右聲道平均造成相位抵消
    if data.dtype == np.uint8:
        audio = (data.astype(np.float64) - 128.0) / 128.0
    elif np.issubdtype(data.dtype, np.signedinteger):
        audio = data.astype(np.float64) / (2 ** (data.dtype.itemsize * 8 - 1))
    elif np.issubdtype(data.dtype, np.floating):
        audio = data.astype(np.float64)
    else:
        raise ValueError(f"不支援的 WAV 資料型別：{data.dtype}")
    if not np.isfinite(audio).all():
        raise ValueError(f"音檔含非有限數值：{path}")
    return fs, audio



def calculate_stft(audio, fs):
    # 兩個音檔使用相同的時間窗長與步距，而非相同的取樣點數。
    window_size = min(len(audio), max(2, round(0.032 * fs)))  # 32 ms
    hop_size = min(window_size, max(1, round(0.008 * fs)))  # 8 ms
    frequencies, times, spectrum = stft(
        audio, fs=fs, window="hann", nperseg=window_size,
        noverlap=window_size - hop_size, nfft=window_size,
        detrend=False, return_onesided=True,
        boundary=None, padded=False, scaling="spectrum",
    )
    # 相同的絕對參考值，不能把兩張圖分別正規化到各自的最大值。
    magnitude_db = 20 * np.log10(np.maximum(np.abs(spectrum), 1e-5))
    return frequencies, times, magnitude_db


def plot_stft_comparison(original_path, filtered_path, *, show=True, save_path=None):
    """讀取兩個 WAV，並上下顯示 STFT 時頻圖。

    original_path：原始 WAV 的絕對路徑（str 或 Path）。
    filtered_path：濾波後 WAV 的絕對路徑（str 或 Path）。
    show：預設 True，顯示圖形視窗；設 False 可供其他函數接續處理。
    save_path：選填，指定時另存圖片；預設不存檔。
    回傳 (fig, axes)，方便後續修改或存圖；呼叫端可用 plt.close(fig) 釋放。
    雙聲道取左聲道，兩張圖共用色階，頻率範圍各自到 Nyquist。
    """
    paths = (Path(original_path), Path(filtered_path))
    for path in paths:
        if not path.is_absolute():
            raise ValueError(f"請提供 WAV 的絕對路徑：{path}")
        if not path.is_file():
            raise FileNotFoundError(f"找不到 WAV 檔案：{path}")
    import matplotlib.pyplot as plt

    fig, axes = plt.subplots(2, 1, figsize=(13, 8), sharex=True,
                             constrained_layout=True)
    max_duration = 0
    for ax, path, title in zip(axes, paths,
                               ("Original WAV", "Output WAV")):
        fs, audio = read_audio(path)
        frequencies, times, db = calculate_stft(audio, fs)
        dt = times[1] - times[0] if len(times) > 1 else len(audio) / fs
        df = frequencies[1] - frequencies[0] if len(frequencies) > 1 else fs / 2
        # STFT 網格等距，imshow 可避免長音檔產生數千萬個網格物件。
        mesh = ax.imshow(db, origin="lower", aspect="auto", interpolation="nearest",
                         extent=(times[0] - dt/2, times[-1] + dt/2,
                                 -df/2000, (frequencies[-1] + df/2)/1000),
                         cmap="magma", vmin=-100, vmax=0)
        ax.set_title(f"{title} | {path.name} | fs = {fs:,} Hz | left channel / mono")
        ax.set_ylabel("Frequency (kHz)")
        ax.set_ylim(0, fs / 2000)  # 各自顯示到 Nyquist 頻率
        max_duration = max(max_duration, len(audio) / fs)
        print(f"{path}: fs={fs} Hz, duration={len(audio)/fs:.3f} s")
    axes[-1].set_xlabel("Time (s)")
    axes[-1].set_xlim(0, max_duration)
    fig.colorbar(mesh, ax=axes, label="STFT magnitude (dB re 1.0)")
    fig.suptitle("STFT comparison | Hann window: 32 ms | hop: 8 ms | shared color scale")
    if save_path is not None:
        fig.savefig(save_path, dpi=180)
        print(f"Saved: {save_path}")
    if show:
        plt.show()
    return fig, axes


def build_lowpass_h(M,w_c):
    """產生長度為 M 的低通 FIR 係數 h[n]，回傳 np.ndarray。"""
    if not isinstance(M, (int, np.integer)) or M < 3:
        raise ValueError("M 必須是大於等於 3 的整數")
    if not 0 < w_c < np.pi:
        raise ValueError("w_c 必須介於 0 與 pi 之間")

    n = np.arange(M, dtype=float)
    offset = n - (M - 1) / 2

    # np.sinc(x) = sin(pi*x) / (pi*x)
    # offset = 0 時，自動得到極限值 w_c / pi
    h = (w_c / np.pi) * np.sinc((w_c / np.pi) * offset)

    w = np.hanning(M)
    return h * w


def plot_dft(signal):
    """輸入一維數位訊號，繪製雙邊 DFT 幅度頻譜。"""
    signal = np.asarray(signal)

    if signal.ndim != 1 or signal.size == 0:
        raise ValueError("輸入必須是非空的一維 np array")

    N = signal.size

    # FFT 是計算 DFT 的快速演算法
    spectrum = np.fft.fftshift(np.fft.fft(signal))
    frequency = np.fft.fftshift(np.fft.fftfreq(N))

    fig, ax = plt.subplots(figsize=(10, 4))
    ax.plot(frequency, np.abs(spectrum))
    ax.set(
        title="DFT Magnitude Spectrum",
        xlabel="Normalized frequency (cycles/sample)",
        ylabel="|X[k]|",
        xlim=(-0.5, 0.5),
    )
    ax.grid(True)
    fig.tight_layout()
    plt.show()

    return fig, ax


def run_exe(exe_path, *args):
    """執行 EXE 並等待完成；執行失敗時拋出例外。"""
    return subprocess.run(
        [str(exe_path), *[str(arg) for arg in args]],
        check=True,
    )


if __name__ == "__main__":
    # 其他函數也可以寫在本檔案；在這裡安排呼叫順序。
    fs, audio = read_audio(input_path)  # 取樣頻率，單位 Hz
    target_sample_rate = 8000  # 目標取樣頻率，單位 Hz
    w_c = 2 * np.pi * (target_sample_rate/2) / fs  # 低通濾波器的截止角頻率，單位 rad/sample
    
    print("正在執行EXE檔案 up down sampling...")
    run_exe(exe_path, input_path,  target_sample_rate,output_path)
    print("EXE檔案執行完成，開始繪製 STFT 比較圖...")

    plot_stft_comparison(
        input_path,
        output_path,
    )
    print("STFT 比較圖繪製完成，開始繪製 DFT 幅度頻譜...")
    h = build_lowpass_h(1025, w_c)
    plot_dft(h)


