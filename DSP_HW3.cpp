// DSP_HW3.cpp : 此檔案包含 'main' 函式。程式會於該處開始執行及結束執行。
//

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <iostream>
#include <windows.h>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <cmath>
using namespace std;

constexpr double PI = (3.14159265359);
const int P = 1025; //濾波器長度


filesystem::path GetExeRoot()
{
    constexpr DWORD capacity = 32768;
    wchar_t buffer[capacity];

    const DWORD length = GetModuleFileNameW(nullptr, buffer, capacity);
    if (length == 0 || length >= capacity) {
        throw runtime_error("Cannot get executable path");
    }

    return filesystem::path(buffer).parent_path();
}

static auto readWav(const char* path) {        //取得絕對位置的wav檔案的資訊   
    struct WavData {
        std::uint32_t sampleRate = 0;
        std::uint16_t bitsPerSample = 0;
        std::vector<std::int16_t> left;
        std::vector<std::int16_t> right;
    } wav;

    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        throw std::runtime_error("Cannot open WAV file");
    }

    const std::streamoff fileSize = file.tellg();
    file.seekg(0);

    // WAV 的數字欄位採 little-endian。
    const auto readLE = [](const unsigned char* bytes, int count) {
        std::uint32_t value = 0;
        for (int i = 0; i < count; ++i) {
            value |= static_cast<std::uint32_t>(bytes[i]) << (8 * i);
        }
        return value;
        };

    unsigned char header[12];
    if (!file.read(reinterpret_cast<char*>(header), sizeof header) ||
        std::memcmp(header, "RIFF", 4) != 0 ||
        std::memcmp(header + 8, "WAVE", 4) != 0) {
        throw std::runtime_error("Invalid RIFF/WAVE header");
    }

    const std::streamoff riffEnd = 8 + static_cast<std::streamoff>(readLE(header + 4, 4));
    if (riffEnd < 12 || riffEnd > fileSize) {
        throw std::runtime_error("Invalid RIFF size or truncated file");
    }

    std::streamoff dataOffset = 0;
    std::uint32_t dataSize = 0;

    // 掃描 fmt 和 data，跳過其他區塊以及奇數長度的填充 byte。
    for (std::streamoff pos = 12; pos < riffEnd;) {
        unsigned char chunk[8];
        file.seekg(pos);
        if (riffEnd - pos < 8 ||
            !file.read(reinterpret_cast<char*>(chunk), sizeof chunk)) {
            throw std::runtime_error("Incomplete WAV chunk header");
        }

        const auto size = readLE(chunk + 4, 4);
        const auto payload = pos + 8;
        pos = payload + size + (size % 2);
        if (pos > riffEnd) {
            throw std::runtime_error("Incomplete WAV chunk");
        }

        if (std::memcmp(chunk, "fmt ", 4) == 0) {
            unsigned char format[16];
            if (size < 16 ||
                !file.read(reinterpret_cast<char*>(format), sizeof format) ||
                readLE(format, 2) != 1 ||       // PCM
                readLE(format + 2, 2) != 2 ||   // 兩個聲道
                readLE(format + 12, 2) != 4 ||  // 每個 stereo frame 為 4 bytes
                readLE(format + 14, 2) != 16) {
                throw std::runtime_error("Expected 16-bit stereo PCM");
            }

            wav.sampleRate = readLE(format + 4, 4);
            wav.bitsPerSample = 16;
        }
        else if (std::memcmp(chunk, "data", 4) == 0 && dataOffset == 0) {
            dataOffset = payload;
            dataSize = size;
        }
    }

    if (wav.sampleRate == 0 || dataOffset == 0 || dataSize % 4 != 0) {
        throw std::runtime_error("Missing format or invalid audio data");
    }

    const auto toSigned16 = [](std::uint32_t value) {
        const auto signedValue = static_cast<std::int32_t>(value);
        return static_cast<std::int16_t>(
            signedValue >= 32768 ? signedValue - 65536 : signedValue);
        };

    const auto frameCount = dataSize / 4;
    wav.left.resize(frameCount);
    wav.right.resize(frameCount);
    file.seekg(dataOffset);

    // 檔案排列為 L[0], R[0], L[1], R[1], ...
    for (std::size_t n = 0; n < frameCount; ++n) {
        unsigned char frame[4];
        if (!file.read(reinterpret_cast<char*>(frame), sizeof frame)) {
            throw std::runtime_error("Incomplete stereo frame");
        }

        wav.left[n] = toSigned16(readLE(frame, 2));
        wav.right[n] = toSigned16(readLE(frame + 2, 2));
    }

    return wav;
}

static void writeWav(const std::string& path,
    const std::vector<std::int16_t>& left,
    const std::vector<std::int16_t>& right,
    std::uint32_t sampleRate)
{
    constexpr std::uint16_t channels = 2;
    constexpr std::uint16_t bitsPerSample = 16;
    constexpr std::uint16_t bytesPerFrame = 4;
    constexpr auto maxU32 = std::numeric_limits<std::uint32_t>::max();

    if (left.size() != right.size()) {
        throw std::invalid_argument("Left and right must have the same length");
    }
    if (sampleRate == 0 || sampleRate > maxU32 / bytesPerFrame) {
        throw std::invalid_argument("Invalid WAV sample rate");
    }
    if (left.size() > (maxU32 - 36u) / bytesPerFrame) {
        throw std::length_error("Audio is too large for a RIFF/WAV file");
    }

    const auto dataBytes =
        static_cast<std::uint32_t>(left.size() * bytesPerFrame);
    const std::uint32_t byteRate = sampleRate * bytesPerFrame;

    std::ofstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("Cannot open output WAV file");
    }

    // WAV 的數字欄位使用 little-endian，先寫最低位的 byte。
    const auto writeLE = [&file](std::uint32_t value, int byteCount) {
        unsigned char bytes[4];
        for (int i = 0; i < byteCount; ++i) {
            bytes[i] = static_cast<unsigned char>((value >> (8 * i)) & 0xFFu);
        }
        file.write(reinterpret_cast<const char*>(bytes), byteCount);
        };

    // RIFF/WAVE 檔頭
    file.write("RIFF", 4);
    writeLE(36u + dataBytes, 4);  // RIFF 大小 = WAV 檔案大小 - 8
    file.write("WAVE", 4);

    // fmt 區塊記錄音訊格式
    file.write("fmt ", 4);
    writeLE(16, 4);              // PCM fmt 區塊的資料長度
    writeLE(1, 2);               // 格式代碼 1 = PCM
    writeLE(channels, 2);
    writeLE(sampleRate, 4);
    writeLE(byteRate, 4);
    writeLE(bytesPerFrame, 2);
    writeLE(bitsPerSample, 2);

    // data 區塊按 L[0], R[0], L[1], R[1], ... 寫入
    file.write("data", 4);
    writeLE(dataBytes, 4);

    for (std::size_t n = 0; n < left.size(); ++n) {
        writeLE(static_cast<std::uint16_t>(left[n]), 2);
        writeLE(static_cast<std::uint16_t>(right[n]), 2);
    }

    file.close();
    if (!file) {
        throw std::runtime_error("Failed to write WAV file");
    }
}


int gcd(int a, int b)
{
    int c = 0;
    while (c < 40)
    {
        if (a == 0)
            return b;
        else if (b == 0)
            return a;
        else if (a > b)
        {
            a -= (a / b) * b; //求餘數
        }
        else if (a < b)
        {
            b -= (b / a) * a;
        }
        else
        {
            return a;
        }
        c++;        //計數器
    }
}

static vector<double> hanning_window(int size)
{
    vector<double> output;
    output.clear();
    double value;
    for (int n = 0; n < size; n++)
    {
        value = 0.5 * (1 - cos(2 * PI * n / (size - 1)));
		output.push_back(value);
    }
    return output;
}

vector<double> Build_lowpass_hn(int M, int fc,int fs,int DC_gain)      //M order , fc = cutoff freq(HZ)
{                                                   //輸出是lowpass(fc) 的 hn 再乘以 Hanning window
    if (M / 2 == 0) //M要是奇數
        M++;
    vector<double> hanning = hanning_window(M);
    vector<double> h;
    double value = 0;
    double w_c = 2 * PI * fc / fs;
    for (int n = 0; n < M; n++)
    {
        if (n == (M - 1) / 2)
            value = w_c / PI;
        else
            value = sin(w_c * (n - (M - 1) / 2))  /  (PI * (n - (M - 1) / 2));

        value = value * DC_gain * hanning[n];     //乘以hanning window
        h.push_back(value);
    }
    return h;
}

static vector<double> convolution(vector<double>x, vector<double>h)
{
    
    if (x.empty() || h.empty()) {
        return {};
    }

    // 完整線性捲積的長度是 Nx + Nh - 1。
    vector<double> y(x.size() + h.size() - 1, 0.0);

    for (size_t i = 0; i < x.size(); ++i) 
    {
        if (x[i] == 0.0)
            continue;
        for (size_t j = 0; j < h.size(); ++j) 
        {
            y[i + j] += x[i] * h[j];
        }
    }

    return y;
}

vector<double> Upscale(vector<double> input, int L , int fs,bool do_filter = false)
{
    vector<double> zero_inserted(input.size() * L, 0.0);
    for (int n = 0; n < input.size(); n++)
    {
        zero_inserted[n * L] = input[n];
    }
    if (!do_filter)     //只做插0
    {
		return zero_inserted;
    }
                                                                        //因為補了0 所以要放大DC GAIN
    vector<double> lowpass_n = Build_lowpass_hn(P, fs/2, fs*L, L);   //截止wc = pi/L => fc = wc/(2pi)*fs => fc = fs/2 
    vector<double> y = convolution(zero_inserted, lowpass_n);           // fs 因為upscale補0 已經變成 fs*L
    return y;
}

vector<double> Downscale(vector<double> input, int M, int fs)
{
    vector<double> lowpass_n = Build_lowpass_hn(P, fs / (2 * M), fs, 1);   //截止wc = pi/M => fc = wc/(2pi)*fs => fc = fs/(2M) 
    vector<double> y = convolution(input, lowpass_n);
    vector<double> downsampled;
    for (int n = 0; n < y.size(); n += M)
    {
        downsampled.push_back(y[n]);
    }
    return downsampled;
}

static void Direct_count(const auto wav ,int L, int M,int fs ,const string& OUTPUT_WAV_path)    //照著課本硬算
{
    vector<double> wav_double_left(wav.left.begin(), wav.left.end());  //將int16_t轉成double
    vector<double> wav_double_right(wav.right.begin(), wav.right.end());

    vector<double> upscaled_left = Upscale(wav_double_left, L, fs, /*do_filter*/true); //將原始訊號sample rate 增加L倍
    vector<double> output_double_left = Downscale(upscaled_left, M, fs * L);
    cout << "左聲道完成" << endl;
    vector<double> upscaled_right = Upscale(wav_double_right, L, fs, /*do_filter*/true);
    vector<double> output_double_right = Downscale(upscaled_right, M, fs * L);
    cout << "右聲道完成" << endl;

    vector<int16_t> output_left(output_double_left.begin(), output_double_left.end());  //將double轉成int16_t
    vector<int16_t> output_right(output_double_right.begin(), output_double_right.end());


    int output_wav_sample_rate = fs * L / M;    //計算輸出wav的sample rate
    int output_wav_sample_count = output_double_left.size();  //計算輸出wav的sample數量

    writeWav(OUTPUT_WAV_path, output_left, output_right, output_wav_sample_rate);  //輸出wav檔案
	cout << "輸出wav檔案完成，取樣率：" << output_wav_sample_rate << " Hz，樣本數：" << output_wav_sample_count << endl;
}

void Merge_filter(auto wav,int L,int M,int fs,const string& OUTPUT_WAV_path)
{
    int fc;
    vector<double> wav_double_left(wav.left.begin(), wav.left.end());  //將int16_t轉成double
    vector<double> wav_double_right(wav.right.begin(), wav.right.end());

    vector<double> upscaled_left = Upscale(wav_double_left, L, fs, /*do_filter*/false); //將原始訊號sample rate 增加L倍
    vector<double> upscaled_right = Upscale(wav_double_right, L, fs, /*do_filter*/false);   //但只要插值 捲積另外做

    if (L > M)
    {
		fc = fs*L / (2 * L);   //因為L>M 所以要用L去算fc
    }
    else
    {
		fc = fs*L / (2 * M);   //因為M>L 所以要用M去算fc
    }
    vector<double> convolved_left = convolution(upscaled_left, Build_lowpass_hn(P, fc, fs * L, L));   //將upscale後的訊號捲積濾波器
	vector<double> convolved_right = convolution(upscaled_right, Build_lowpass_hn(P, fc, fs * L, L));

	vector<double> output_double_left = Downscale(convolved_left, M, fs * L);   //將捲積後的訊號downscale
	vector<double> output_double_right = Downscale(convolved_right, M, fs * L);

    vector<int16_t> output_left(output_double_left.begin(), output_double_left.end());  //將double轉成int16_t
    vector<int16_t> output_right(output_double_right.begin(), output_double_right.end());

	int output_wav_sample_rate = fs * L / M;    //計算輸出wav的sample rate
	int output_wav_sample_count = output_left.size();  //計算輸出wav的sample數量

    writeWav(OUTPUT_WAV_path, output_left, output_right, output_wav_sample_rate);  //輸出wav檔案
    cout << "輸出wav檔案完成，取樣率：" << output_wav_sample_rate << " Hz，樣本數：" << output_wav_sample_count << endl;

}


// 使用多相濾波器進行重採樣

vector<double> ResamplePolyphase(const vector<double>& input,
    int L, int M, int fs)
{
    if (L <= 0 || M <= 0 || fs <= 0) {
        throw invalid_argument("L, M and fs must be positive");
    }
    if (input.empty()) {
        return {};
    }

    const int fs_up = fs * L;
    const double fc = fs_up / (2.0 * max(L, M));
    const auto h = Build_lowpass_hn(P, fc, fs_up, L);

    const auto up = static_cast<size_t>(L);
    const auto down = static_cast<size_t>(M);

    // 沿用暴力版的長度，保留完整的捲積尾端。
    const size_t filtered_size = input.size() * up + h.size() - 1;
    vector<double> output(1 + (filtered_size - 1) / down, 0.0);

    for (size_t m = 0; m < output.size(); ++m) {
        const size_t n = m * down;       // 暴力版中會保留的輸出位置
        const size_t q = n / up;         // 對應的原始輸入位置
        const size_t phase = n % up;     // 這次從哪個濾波係數開始

        double sum = 0.0;
        for (size_t r = 0, j = phase; j < h.size() && r <= q; ++r, j += up) {
            const size_t i = q - r;
            if (i < input.size()) {
                sum += input[i] * h[j];
            }
        }
        output[m] = sum;
    }

    return output;
}


void Polysample(const auto wav, int L, int M, int fs, const string& OUTPUT_WAV_path) 
{
    vector<double> wav_double_left(wav.left.begin(), wav.left.end());  //將int16_t轉成double
    vector<double> wav_double_right(wav.right.begin(), wav.right.end());
    vector<double>output_double_left = ResamplePolyphase(wav_double_left, L, M, fs);
    vector<double>output_double_right = ResamplePolyphase(wav_double_right, L, M, fs);

    vector<int16_t> output_left(output_double_left.begin(), output_double_left.end());  //將double轉成int16_t
    vector<int16_t> output_right(output_double_right.begin(), output_double_right.end());
    
    int output_wav_sample_rate = fs * L / M;    //計算輸出wav的sample rate
    int output_wav_sample_count = output_left.size();  //計算輸出wav的sample數量

    writeWav(OUTPUT_WAV_path, output_left, output_right, output_wav_sample_rate);  //輸出wav檔案
    cout << "輸出wav檔案完成，取樣率：" << output_wav_sample_rate << " Hz，樣本數：" << output_wav_sample_count << endl;

}
//多相濾波器函數結束


int main(int argc, char* argv[])
{
    const bool defaultMode = (argc == 1);
    if (!defaultMode && argc != 4) {
        cerr << "Usage: " << argv[0]
            << " [input.wav target_sample_rate output.wav]\n";
        return 1;
    }
   
    //讀取WAV
    
    try {
        string inputPath;
        string outputPath;
		int target_fs = 8000;   //預設目標sample rate = 8000Hz

        if (defaultMode) {  // 使用預設的檔案名稱和取樣率
            const auto root = GetExeRoot();
            inputPath = (root / "input.wav").string();
            outputPath = (root / "output.wav").string();
        }
        else {
            inputPath = argv[1];
            outputPath = argv[3];

            const string_view rate = argv[2];
            const auto end = rate.data() + rate.size();
            const auto [ptr, ec] = from_chars(rate.data(), end, target_fs);

            if (ec != errc{} || ptr != end || target_fs <= 0) {
                throw invalid_argument("Target sample rate must be a positive integer");
            }
        }

        
        const auto wav = readWav(inputPath.c_str());
        const auto maxInt = numeric_limits<int>::max();
        if (wav.sampleRate > static_cast<unsigned>(maxInt)) {   //檢查是否太過離譜
            throw invalid_argument("Input sample rate is too large");
        }

            std::cout << "取樣率：" << wav.sampleRate << " Hz\n";
            std::cout << "位元深度：" << wav.bitsPerSample << " bits\n";
            std::cout << "每個聲道的樣本數：" << wav.left.size() << '\n';
			int fs = wav.sampleRate;  //更新原始取樣率
            int div = gcd(fs, target_fs);
            int L = target_fs / div;    //放大倍率  
            int M = fs / div;           //縮小倍率

            // 印出前 5 組左右聲道樣本。
            /*for (std::size_t n = 0; n < wav.left.size() && n < 20; ++n)
            {
                std::cout << "n = " << n
                << "，左 = " << wav.left[n]
                << "，右 = " << wav.right[n] << '\n';
            }*/
            //讀取WAV完畢


            //暴力硬算  PART 1
            //cout << "開始暴力計算" << endl;
            //Direct_count(wav, L, M, fs, outputPath);
			// 因為有乘以一個hanning window 所以會有些微的誤差 
            // 以300HZ為例 會有12%的誤差 符合hanning window的特性
			// 這邊硬算會很久 做完整個捲積 會花大概 5分鐘以上 所以我就不做了
			// 暴力硬算結束 PART 1 END

			// PART 2
			/*cout << "合併濾波器的計算" << endl;
            Merge_filter(wav, L, M, fs, outputPath);
			cout << "合併濾波器計算完成" << endl;*/
            
			// PART 3
			cout << "多相濾波器的計算" << endl;
			Polysample(wav, L, M, fs, outputPath);
			cout << "多相濾波器計算完成" << endl;

            return 0;


        }
    catch (const std::exception& e) {
        std::cerr << "讀取失敗：" << e.what() << '\n';
        return 1;
    }
    
    
    

    //讀取WAV完畢
}

// 執行程式: Ctrl + F5 或 [偵錯] > [啟動但不偵錯] 功能表
// 偵錯程式: F5 或 [偵錯] > [啟動偵錯] 功能表

// 開始使用的提示: 
//   1. 使用 [方案總管] 視窗，新增/管理檔案
//   2. 使用 [Team Explorer] 視窗，連線到原始檔控制
//   3. 使用 [輸出] 視窗，參閱組建輸出與其他訊息
//   4. 使用 [錯誤清單] 視窗，檢視錯誤
//   5. 前往 [專案] > [新增項目]，建立新的程式碼檔案，或是前往 [專案] > [新增現有項目]，將現有程式碼檔案新增至專案
//   6. 之後要再次開啟此專案時，請前往 [檔案] > [開啟] > [專案]，然後選取 .sln 檔案
