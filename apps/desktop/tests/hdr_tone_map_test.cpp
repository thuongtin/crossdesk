// Quy đổi khung hình HDR (scRGB FP16) về SDR BT.709 của máy chủ Windows.
// Mặc định chạy 200000 màu ngẫu nhiên; CROSSDESK_VERIFY_LONG=1 (scripts/verify_local.sh --long) chạy 20 triệu.
// Phần số học chạy trên cả ba máy. Riêng trên Windows, test còn dựng HdrToneMapper thật trên WARP (bộ dựng
// hình bằng phần mềm của Direct3D) với khung hình tổng hợp, nên không đụng tới màn hình hay công tắc HDR nào.

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
// MinGW chỉ khai báo GetDpiForMonitor (windows_thread_dpi.h) khi đích là Windows 8.1 trở lên; MSVC mặc định Windows 10.
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WINVER
#define WINVER _WIN32_WINNT
#endif
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <limits>
#include <string_view>
#include <utility>
#include <vector>

#include "hdr_tone_map_math.h"
#ifdef _WIN32
#include "hdr_capture.cpp"
#endif

namespace {

using Pixel = std::array<uint16_t, 4>;
using Bgra = std::array<uint8_t, 4>;

constexpr uint16_t kOne = 0x3c00, kInfinity = 0x7c00, kNegativeInfinity = 0xfc00, kNan = 0x7e00;

int failures = 0;

void Expect(bool condition, const char* message) {
  if (condition) return;
  ++failures;
  std::fprintf(stderr, "FAILED: %s\n", message);
}

// splitmix64: cùng seed cho cùng dãy trên mọi nền tảng, khác với std::uniform_*.
class SeededRng {
 public:
  explicit SeededRng(uint64_t seed) : state_(seed) {}
  uint64_t Next() {
    uint64_t z = (state_ += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
  }
  double Unit() { return static_cast<double>(Next() >> 11) * 0x1p-53; }
  double Between(double low, double high) { return low + (high - low) * Unit(); }

 private:
  uint64_t state_;
};

// Giá trị của half theo đúng định nghĩa IEEE 754, tính bằng double và ldexp, không dùng lại cách ghép bit của
// mã thật.
double HalfValue(uint16_t bits) {
  const int exponent = (bits >> 10) & 0x1f, mantissa = bits & 0x3ff;
  const double magnitude =
      exponent ? std::ldexp(1.0 + mantissa / 1024.0, exponent - 15) : std::ldexp(mantissa / 1024.0, -14);
  return bits & 0x8000 ? -magnitude : magnitude;
}

// Half gần nhất của một số hữu hạn, tìm bằng chia đôi trên HalfValue.
uint16_t NearestHalf(double value) {
  const double magnitude = std::abs(value);
  uint16_t low = 0, high = 0x7bff;
  while (high - low > 1) {
    const uint16_t middle = static_cast<uint16_t>((low + high) / 2);
    (HalfValue(middle) <= magnitude ? low : high) = middle;
  }
  const uint16_t nearest = magnitude - HalfValue(low) <= HalfValue(high) - magnitude ? low : high;
  return static_cast<uint16_t>(nearest | (value < 0 ? 0x8000 : 0));
}

// EOTF của sRGB theo IEC 61966-2-1: mã 8 bit của một điểm ảnh SDR ứng với độ sáng tuyến tính nào.
double SrgbToLinear(double code) {
  const double value = code / 255.0;
  return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
}

Pixel MakePixel(double red, double green, double blue) {
  return {NearestHalf(red), NearestHalf(green), NearestHalf(blue), kOne};
}

Bgra ToneMap(const Pixel& pixel, float white) {
  Bgra result{};
  crossdesk::ToneMapScRgbRow(pixel.data(), result.data(), 1, 1.0f / white);
  return result;
}

void DecodesEveryHalf() {
  int wrong = 0;
  for (uint32_t value = 0; value <= 0xffff; ++value) {
    const uint16_t bits = static_cast<uint16_t>(value);
    const float decoded = crossdesk::DecodeScRgbChannel(bits);
    const bool finite = (bits & 0x7c00) != 0x7c00;
    // Vô cực dương là điểm cực sáng; NaN và vô cực âm không được phép lan sang kênh khác.
    const double expected = finite ? HalfValue(bits) : bits == kInfinity ? 1000.0 : 0.0;
    wrong += static_cast<double>(decoded) != expected;
  }
  Expect(wrong == 0, "every one of the 65536 half values decodes to its exact IEEE 754 value");
}

struct Reference {
  const char* name;
  std::array<uint16_t, 3> rgb;
  float white;
  std::array<uint8_t, 3> expected;
};

// Giá trị mong đợi tính ngoài C++ bằng số học thập phân 50 chữ số từ mô tả của phép quy đổi: nén gam màu về
// BT.709 giữ nguyên độ sáng, chia cho trắng SDR, giữ nguyên tới 0.8 rồi uốn phần sáng hơn, sau cùng mã hoá sRGB.
constexpr Reference kReferences[] = {
    {"black", {0x0000, 0x0000, 0x0000}, 2.5f, {0, 0, 0}},
    {"SDR mid grey with white at 200 nits", {0x3733, 0x3733, 0x3733}, 2.5f, {118, 118, 118}},
    {"SDR mid grey with white at 80 nits", {0x31c3, 0x31c3, 0x31c3}, 1.0f, {118, 118, 118}},
    {"shadow on the linear part of sRGB", {0x1d1f, 0x1d1f, 0x1d1f}, 2.5f, {7, 7, 7}},
    {"SDR reference white", {0x4100, 0x4100, 0x4100}, 2.5f, {243, 243, 243}},
    {"highlight at twice SDR white", {0x4500, 0x4500, 0x4500}, 2.5f, {252, 252, 252}},
    {"highlight at 1000 nits", {0x4a40, 0x4a40, 0x4a40}, 2.5f, {254, 254, 254}},
    {"highlight at 10000 nits", {0x57d0, 0x57d0, 0x57d0}, 2.5f, {255, 255, 255}},
    {"SDR red", {0x4100, 0x0000, 0x0000}, 2.5f, {243, 0, 0}},
    {"SDR orange", {0x3e00, 0x38cd, 0x2e66}, 2.5f, {203, 134, 56}},
    {"orange highlight", {0x4a40, 0x4500, 0x3c00}, 2.5f, {254, 169, 80}},
    {"BT.2020 green at half white", {0xb9e0, 0x3daa, 0xb006}, 2.5f, {0, 181, 101}},
    {"BT.2020 red at half white", {0x4027, 0xb0fc, 0xa5d3}, 2.5f, {204, 0, 53}},
    {"BT.2020 blue at half white", {0xadd3, 0xa150, 0x3d98}, 2.5f, {0, 32, 141}},
    {"Display P3 red at white", {0x4220, 0xaeb8, 0xaa4e}, 2.5f, {245, 0, 34}},
    {"Display P3 green at white", {0xb87e, 0x4136, 0xb24a}, 2.5f, {0, 242, 90}},
    {"color with negative luminance", {0x3800, 0xbc00, 0x3800}, 2.5f, {0, 0, 0}},
    {"infinite highlight", {kInfinity, kInfinity, kInfinity}, 2.5f, {255, 255, 255}},
    {"NaN and negative infinity next to green", {kNan, 0x3d00, kNegativeInfinity}, 2.5f, {0, 188, 0}},
};

void MatchesReferenceColors() {
  for (const Reference& reference : kReferences) {
    const auto& [red, green, blue] = reference.rgb;
    const Bgra mapped = ToneMap({red, green, blue, 0}, reference.white);
    const bool equal = mapped == Bgra{reference.expected[2], reference.expected[1], reference.expected[0], 255};
    if (!equal)
      std::fprintf(stderr, "%s: got %d %d %d\n", reference.name, mapped[2], mapped[1], mapped[0]);
    Expect(equal, reference.name);
  }
}

// Đây là lỗi "màu bạc" mà phép quy đổi tồn tại để chặn: nội dung SDR trên màn hình HDR phải ra đúng mã màu như
// khi màn hình đó ở chế độ SDR, với mọi mức trắng SDR mà Windows cho chọn (80 tới 480 nit).
void KeepsSdrContent() {
  for (double nits = 80; nits <= 480; nits += 8) {
    const float white = static_cast<float>(nits / 80.0);
    int previous = -1;
    for (int code = 0; code <= 255; ++code) {
      const double linear = SrgbToLinear(code);
      const Bgra mapped = ToneMap(MakePixel(linear * white, linear * white, linear * white), white);
      Expect(mapped[0] == mapped[1] && mapped[1] == mapped[2], "SDR greys stay neutral");
      // 0.8 tuyến tính ứng với mã 230.9; từ đó trở lên là phần vai nhường chỗ cho điểm sáng HDR.
      if (code <= 230) Expect(mapped[0] == code, "SDR content keeps its code on an HDR display");
      else Expect(mapped[0] <= code && mapped[0] >= 230, "SDR whites stay bright below the HDR highlights");
      Expect(mapped[0] >= previous, "SDR greys keep their order");
      previous = mapped[0];
      if (failures) return;
    }
  }
}

Pixel RandomPixel(SeededRng& rng) {
  // Trải đều theo thang log từ bóng tối tới điểm cực sáng; một nửa số điểm có kênh âm (ngoài gam BT.709).
  const double level = std::exp2(rng.Between(-10, 7));
  std::array<double, 3> rgb{};
  for (double& channel : rgb) channel = level * rng.Unit();
  if (rng.Next() % 2) rgb[rng.Next() % 3] *= -rng.Between(0, 0.5);
  return MakePixel(rgb[0], rgb[1], rgb[2]);
}

double Luminance(const Bgra& bgra) {
  return 0.2126 * SrgbToLinear(bgra[2]) + 0.7152 * SrgbToLinear(bgra[1]) + 0.0722 * SrgbToLinear(bgra[0]);
}

void PropertiesHold(uint64_t seed, int rounds) {
  SeededRng rng(seed);
  for (int round = 0; round < rounds && !failures; ++round) {
    const float white = static_cast<float>(rng.Between(1, 6));
    const Pixel pixel = RandomPixel(rng);
    const Bgra mapped = ToneMap(pixel, white);
    Expect(mapped[3] == 255, "the mapped frame is opaque");

    // Thứ tự sáng tối giữa ba kênh không đảo, nên sắc màu không đổi.
    for (int a = 0; a < 3; ++a)
      for (int b = 0; b < 3; ++b)
        if (HalfValue(pixel[a]) >= HalfValue(pixel[b]))
          Expect(mapped[2 - a] >= mapped[2 - b], "the order of the channels is kept");

    // Cùng một màu được chiếu sáng gấp đôi thì không kênh nào được tối đi.
    Pixel brighter = pixel;
    for (int channel = 0; channel < 3; ++channel)
      brighter[channel] = NearestHalf(HalfValue(pixel[channel]) * 2);
    const Bgra brighter_mapped = ToneMap(brighter, white);
    for (int channel = 0; channel < 3; ++channel)
      Expect(brighter_mapped[channel] + 1 >= mapped[channel], "a brighter color never maps darker");

    const double red = HalfValue(pixel[0]) / white, green = HalfValue(pixel[1]) / white,
                 blue = HalfValue(pixel[2]) / white;
    const double luminance = 0.2126 * red + 0.7152 * green + 0.0722 * blue;
    if (luminance <= 0) {
      Expect(mapped == Bgra{0, 0, 0, 255}, "a color without light maps to black");
      continue;
    }
    // Nén gam màu không được làm sáng hay tối màu, miễn là màu còn nằm dưới đầu gối của đường cong.
    const double lowest = std::min({red, green, blue, 0.0});
    const double peak = (std::max({red, green, blue}) - lowest) * luminance / (luminance - lowest);
    if (peak <= 0.79) {
      // Mỗi kênh lệch tối đa nửa mã do làm tròn 8 bit.
      const double code = *std::max_element(mapped.begin(), mapped.begin() + 3);
      const double tolerance = SrgbToLinear(code + 1) - SrgbToLinear(std::max(code - 1, 0.0));
      Expect(std::abs(Luminance(mapped) - luminance) <= tolerance, "gamut compression keeps the luminance");
    } else if (peak >= 0.81) {
      const double code = *std::max_element(mapped.begin(), mapped.begin() + 3);
      Expect(code >= 230, "highlights stay above every unchanged color");
    }
  }
}

void MapsRowsWithoutTouchingNeighbours(uint64_t seed) {
  SeededRng rng(seed);
  for (unsigned width = 0; width <= 33; ++width) {
    std::vector<Pixel> row(width);
    for (Pixel& pixel : row) pixel = RandomPixel(rng);
    std::vector<Bgra> mapped(width + 1, Bgra{1, 2, 3, 4});
    crossdesk::ToneMapScRgbRow(width ? row[0].data() : nullptr, mapped[0].data(), width, 1.0f / 2.5f);
    for (unsigned x = 0; x < width; ++x)
      Expect(mapped[x] == ToneMap(row[x], 2.5f), "each pixel of a row maps on its own");
    Expect(mapped[width] == Bgra{1, 2, 3, 4}, "nothing is written past the end of the row");
  }
}

#ifdef _WIN32

using Microsoft::WRL::ComPtr;

struct WarpDevice {
  ComPtr<ID3D11Device> device;
  ComPtr<ID3D11DeviceContext> context;
};

bool CreateWarp(D3D_FEATURE_LEVEL level, WarpDevice* warp) {
  const HRESULT result =
      D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, &level, 1,
                        D3D11_SDK_VERSION, warp->device.GetAddressOf(), nullptr, warp->context.GetAddressOf());
  if (FAILED(result)) std::fprintf(stderr, "D3D11CreateDevice(WARP, %#x): %#lx\n", level, result);
  return SUCCEEDED(result);
}

ComPtr<ID3D11Texture2D> CreateFrame(const WarpDevice& warp, const std::vector<Pixel>& pixels, UINT width,
                                    DXGI_FORMAT format = DXGI_FORMAT_R16G16B16A16_FLOAT) {
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = width;
  desc.Height = static_cast<UINT>(pixels.size()) / width;
  desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
  desc.Format = format;
  desc.Usage = D3D11_USAGE_DEFAULT;
  desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  const D3D11_SUBRESOURCE_DATA data{pixels.data(), width * static_cast<UINT>(sizeof(Pixel)), 0};
  ComPtr<ID3D11Texture2D> texture;
  Expect(SUCCEEDED(warp.device->CreateTexture2D(&desc, &data, texture.GetAddressOf())), "synthetic frame created");
  return texture;
}

std::vector<Bgra> ReadBack(const WarpDevice& warp, ID3D11Texture2D* output) {
  D3D11_TEXTURE2D_DESC desc{};
  output->GetDesc(&desc);
  Expect(desc.Format == DXGI_FORMAT_B8G8R8A8_UNORM, "the mapped frame has the format of an SDR frame");
  std::vector<Bgra> pixels(static_cast<size_t>(desc.Width) * desc.Height);
  desc.Usage = D3D11_USAGE_STAGING;
  desc.BindFlags = 0;
  desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  ComPtr<ID3D11Texture2D> staging;
  D3D11_MAPPED_SUBRESOURCE mapped{};
  if (FAILED(warp.device->CreateTexture2D(&desc, nullptr, staging.GetAddressOf()))) {
    Expect(false, "readback texture created");
    return pixels;
  }
  warp.context->CopyResource(staging.Get(), output);
  if (FAILED(warp.context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) {
    Expect(false, "mapped frame read back");
    return pixels;
  }
  for (UINT y = 0; y < desc.Height; ++y)
    std::memcpy(&pixels[static_cast<size_t>(y) * desc.Width],
                static_cast<const uint8_t*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch,
                desc.Width * sizeof(Bgra));
  warp.context->Unmap(staging.Get(), 0);
  return pixels;
}

struct Difference {
  int worst = 0;
  size_t channels = 0, differing = 0;
};

void CompareWithMath(const std::vector<Pixel>& source, const std::vector<Bgra>& mapped, float white,
                     Difference* difference) {
  Expect(source.size() == mapped.size(), "the mapped frame has the size of the source");
  for (size_t i = 0; i < source.size() && i < mapped.size(); ++i) {
    const Bgra expected = ToneMap(source[i], white);
    for (int channel = 0; channel < 4; ++channel) {
      const int error = std::abs(expected[channel] - mapped[i][channel]);
      difference->worst = std::max(difference->worst, error);
      difference->differing += error != 0;
      ++difference->channels;
    }
  }
}

std::vector<Pixel> SyntheticFrame(uint64_t seed, size_t count) {
  SeededRng rng(seed);
  std::vector<Pixel> pixels;
  for (const Reference& reference : kReferences)
    pixels.push_back({reference.rgb[0], reference.rgb[1], reference.rgb[2], kOne});
  while (pixels.size() < count) pixels.push_back(RandomPixel(rng));
  pixels.resize(count);
  return pixels;
}

// Bộ quy đổi thật phải cho cùng màu với phép tính đã kiểm ở trên. `may_round` cho phép shader lệch một mã ở
// tối đa 1% số kênh, vì hàm pow của bộ dựng hình và của CPU làm tròn khác nhau sát ranh giới giữa hai mã.
void MapperMatchesMath(uint64_t seed, D3D_FEATURE_LEVEL level, bool may_round, const char* path) {
  WarpDevice warp;
  if (!CreateWarp(level, &warp)) {
    Expect(false, "WARP device created");
    return;
  }
  crossdesk::HdrToneMapper mapper;
  Expect(FAILED(mapper.Remap(warp.context.Get(), 2.5f)), "nothing to remap before the first frame");
  Difference difference;
  // Đổi cỡ khung hình giữa chừng như khi màn hình đổi độ phân giải, rồi quay lại cỡ cũ.
  for (const auto& [width, height] : {std::pair{64u, 48u}, {37u, 29u}, {64u, 48u}}) {
    const std::vector<Pixel> pixels = SyntheticFrame(seed++, static_cast<size_t>(width) * height);
    const auto frame = CreateFrame(warp, pixels, width);
    if (failures) return;
    Expect(SUCCEEDED(mapper.Convert(warp.context.Get(), frame.Get(), 2.5f)), "synthetic HDR frame converted");
    if (failures) return;
    CompareWithMath(pixels, ReadBack(warp, mapper.Output()), 2.5f, &difference);
    // Người dùng kéo thanh "SDR content brightness": khung cũ được quy đổi lại với mức trắng mới.
    Expect(SUCCEEDED(mapper.Remap(warp.context.Get(), 4.0f)), "last frame remapped");
    CompareWithMath(pixels, ReadBack(warp, mapper.Output()), 4.0f, &difference);
  }
  const auto frame = CreateFrame(warp, SyntheticFrame(seed, 16), 4);
  for (const float white : {0.0f, -1.0f, std::numeric_limits<float>::infinity(),
                            std::numeric_limits<float>::quiet_NaN()})
    Expect(mapper.Convert(warp.context.Get(), frame.Get(), white) == E_INVALIDARG, "invalid white level refused");
  const auto sdr_frame = CreateFrame(warp, SyntheticFrame(seed, 16), 4, DXGI_FORMAT_B8G8R8A8_UNORM);
  Expect(mapper.Convert(warp.context.Get(), sdr_frame.Get(), 2.5f) == E_INVALIDARG, "SDR frame refused");
  std::printf("note: %s on WARP: %zu of %zu channels differ from the math, by %d at most\n", path,
              difference.differing, difference.channels, difference.worst);
  Expect(may_round ? difference.worst <= 1 && difference.differing * 100 <= difference.channels
                   : difference.differing == 0,
         "the mapper agrees with the reference math");
}

#endif

}  // namespace

int main() {
  constexpr uint64_t seed = 20261214;
  const char* long_mode = std::getenv("CROSSDESK_VERIFY_LONG");
  const int rounds = long_mode && std::string_view(long_mode) == "1" ? 20000000 : 200000;
  DecodesEveryHalf();
  MatchesReferenceColors();
  KeepsSdrContent();
  PropertiesHold(seed, rounds);
  MapsRowsWithoutTouchingNeighbours(seed);
#ifdef _WIN32
  MapperMatchesMath(seed, D3D_FEATURE_LEVEL_11_0, true, "capture shader");
  // Feature level 9_3 không nhận shader 4.0, nên bộ quy đổi phải lùi về đường CPU và cho đúng từng mã.
  MapperMatchesMath(seed, D3D_FEATURE_LEVEL_9_3, false, "CPU fallback");
#else
  std::printf("note: the capture shader is compared with this math on Windows only\n");
#endif
  if (failures) {
    std::fprintf(stderr, "hdr_tone_map_test: %d failures (seed %llu)\n", failures,
                 static_cast<unsigned long long>(seed));
    return 1;
  }
  std::printf("note: seed %llu, %d rounds\n", static_cast<unsigned long long>(seed), rounds);
  std::printf("hdr_tone_map_test passed\n");
  return 0;
}
