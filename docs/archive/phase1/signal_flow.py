import numpy as np
np.random.seed(42)

# ==========================================
# تنظیمات سیستم
# ==========================================
N = 8               # اندازه FFT (تعداد زیرحامل‌ها)
N_sym = 2           # تعداد سمبول OFDM در هر فریم
N_cp = 2            # طول پیشوند چرخشی (CP)
M = 16              # مدولاسیون 16-QAM
m = int(np.log2(M)) # ۴ بیت به ازای هر سمبول
fs = 5e6            # نرخ نمونه‌برداری (5 MHz -> Ts = 200 ns)
f_D = 5.0           # حداکثر فرکانس داپلر (EPA5 -> 5 Hz)
T_frame = 0.010     # طول زمانی هر فریم (10 ms)
SNR_dB = 15.0       # نسبت سیگنال به نویز (dB)

null_bins  = [0, 4]
pilot_bins = [1, 5]
data_bins  = [2, 3, 6, 7]
frame_capacity_bits = len(data_bins) * N_sym * m  # 32 بیت

# ==========================================
# قدم ۱: تولید پکت دیتا + CRC-16 + Padding
# ==========================================
K = 14
payload_bits = np.random.randint(0, 2, size=K)

def compute_crc16_ccitt(bits):
    poly = np.array([1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1], dtype=int)
    reg = np.zeros(16, dtype=int)
    for b in bits:
        feedback = b ^ reg[0]
        reg[:-1] = reg[1:]
        reg[-1] = 0
        if feedback:
            reg ^= poly
    return reg

crc_bits = compute_crc16_ccitt(payload_bits)
pad_bits = np.zeros(frame_capacity_bits - (K + len(crc_bits)), dtype=int)
codeword_bits = np.concatenate([payload_bits, crc_bits, pad_bits])

# ==========================================
# قدم ۲: نگاشت Gray با انرژی واحد (16-QAM)
# ==========================================
gray_2bit_to_level = {(0, 0): -3, (0, 1): -1, (1, 1): +1, (1, 0): +3}

def gray_16qam_map(bits):
    d16 = 1.0 / np.sqrt(10.0)
    bits_reshaped = bits.reshape(-1, 4)
    symbols = np.zeros(len(bits_reshaped), dtype=complex)
    for idx, b4 in enumerate(bits_reshaped):
        I = gray_2bit_to_level[(b4[0], b4[1])]
        Q = gray_2bit_to_level[(b4[2], b4[3])]
        symbols[idx] = (I + 1j * Q) * d16
    return symbols

data_symbols = gray_16qam_map(codeword_bits)

# ==========================================
# قدم ۳: چیدمان روی شبکه منابع (8 x 2)
# ==========================================
X_grid = np.zeros((N, N_sym), dtype=complex)
X_grid[pilot_bins, :] = 1.0 + 0j
X_grid[data_bins, 0] = data_symbols[0:4]
X_grid[data_bins, 1] = data_symbols[4:8]

# ==========================================
# قدم ۴: IFFT یکانی و افزودن CP
# ==========================================
x_time = np.fft.ifft(X_grid, axis=0, norm='ortho')
x_cp = np.vstack([x_time[-N_cp:, :], x_time])
tx_stream = x_cp.T.flatten()  # طول: 20 نمونه

# ==========================================
# قدم ۵: کانال TDL Rayleigh (پروفیل EPA) + AR(1) + AWGN
# ==========================================
# ۳. ضریب همبستگی بین‌فریمی AR(1)
def j0(x):
    theta = np.linspace(0, np.pi, 200)
    return np.mean(np.cos(x * np.sin(theta)))
        

class TDLRayleighEPA:
    def __init__(self, fs, f_D, T_frame):
        # ۱. مشخصات استاندارد 3GPP EPA
        delays_ns = np.array([0, 30, 70, 90, 110, 190, 410])
        powers_dB = np.array([0.0, -1.0, -2.0, -3.0, -8.0, -17.2, -20.8])
        
        # تبدیل به مقیاس خطی و نرمال‌سازی توان کل به 1
        powers_lin = 10 ** (powers_dB / 10.0)
        P_norm = powers_lin / np.sum(powers_lin)
        
        # ۲. گسسته‌سازی تأخیرها و جمع توان مسیرهایی که در یک نمونه می‌افتند
        d_samples = np.round(delays_ns * 1e-9 * fs).astype(int)
        self.L = np.max(d_samples) + 1
        self.P_discrete = np.zeros(self.L)
        for d, p in zip(d_samples, P_norm):
            self.P_discrete[d] += p
            
        
        self.rho = j0(2 * np.pi * f_D * T_frame)
        self.h = None  # نگهداری ضرایب فریم قبلی

    def _draw_rayleigh_taps(self):
        return np.sqrt(self.P_discrete / 2.0) * (
            np.random.randn(self.L) + 1j * np.random.randn(self.L)
        )

    def step_frame(self):
        """تولید یا آپدیت ضرایب کانال برای فریم جدید با فرآیند AR(1)"""
        if self.h is None:
            self.h = self._draw_rayleigh_taps()
        else:
            w = self._draw_rayleigh_taps()
            self.h = self.rho * self.h + np.sqrt(1 - self.rho**2) * w
        return self.h

    def apply(self, tx_signal, snr_dB):
        """اعمال کانولوشن TDL و افزودن نویز AWGN"""
        rx_noiseless = np.convolve(tx_signal, self.h)[:len(tx_signal)]
        
        # چون IFFT یکانی است، واریانس نویز در زمان و فرکانس یکی است
        snr_lin = 10 ** (snr_dB / 10.0)
        sigma2 = 1.0 / snr_lin
        noise = np.sqrt(sigma2 / 2.0) * (
            np.random.randn(len(tx_signal)) + 1j * np.random.randn(len(tx_signal))
        )
        return rx_noiseless + noise, sigma2

# ساخت کانال و اعمال آن روی فریم ۰
channel = TDLRayleighEPA(fs=fs, f_D=f_D, T_frame=T_frame)
h_frame0 = channel.step_frame()
rx_stream, sigma2_true = channel.apply(tx_stream, snr_dB=SNR_dB)

# برای دیدن تغییر نرم کانال، یک فریم هم جلو می‌رویم (فریم ۱)
h_frame1 = channel.step_frame()

print("ضرایب کانال فریم ۰:", h_frame0)
print("ضرایب کانال فریم ۱:", h_frame1)