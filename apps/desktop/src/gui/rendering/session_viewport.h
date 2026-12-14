#ifndef CROSSDESK_GUI_RENDERING_SESSION_VIEWPORT_H_
#define CROSSDESK_GUI_RENDERING_SESSION_VIEWPORT_H_

#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>
#include <vector>

#include <display_resolution.h>
#include <preview_subscription.h>
#include "features/gallery/preview_resolution.h"

// Giới hạn hình của một phiên theo số pixel vật lý mà viewer hiện được.
//
// Host đã có sẵn lệnh giới hạn kích thước cho từng viewer (deskhub_preview v2 ->
// MiniRtcUpdateVideoResolution), nhưng cửa sổ phiên thường luôn xin khung gốc: host 4K vẫn mã hoá
// 4K cho một cửa sổ 1280x720 rồi viewer tự thu nhỏ. Phần này tính giới hạn cần gửi từ kích thước
// vùng hình của mọi cửa sổ đang hiện trong phiên, và quyết định lúc nào thì gửi: mỗi lần đổi giới
// hạn là host dựng lại bộ mã hoá và gửi khung khoá, nên không gửi trong lúc người dùng còn kéo mép
// cửa sổ và không gửi khi kích thước luồng không đổi.
namespace crossdesk::session_viewport {

using Size = gallery::PreviewResolution;

// Một vùng hiện video của phiên: cửa sổ phiên, cửa sổ màn hình riêng hoặc ô DeskHub.
struct View {
  Size area;    // Pixel vật lý của vùng hình trên máy viewer.
  Size source;  // Pixel khung host chụp; {} khi host chưa cho biết.
};

// Từ tỷ lệ này trở lên, thu nhỏ ở host tiết kiệm chưa tới một phần năm số pixel mà lại làm chữ
// qua thêm một lần lấy mẫu lại, nên giữ khung gốc.
inline constexpr double kFullSourceScale = 0.9;
// Trần số pixel của bộ mã hoá MiniRTC; khung chụp lớn hơn đã bị thu về mức này từ trước.
inline constexpr double kMaxStreamPixels = 3840.0 * 2160.0;
// Bộ mã hoá phần cứng từ chối khung quá nhỏ, nên cửa sổ thu bé hơn nữa vẫn xin ít nhất cỡ này.
inline constexpr Size kMinArea{320, 180};

inline bool Known(Size size) { return size.width >= 2 && size.height >= 2; }

// Kích thước khung host chụp của một màn hình. Danh sách màn hình của Windows tính bằng pixel vật
// lý, của macOS tính bằng point; với host không gửi đủ thông tin thì trả {} để nơi gọi dùng thẳng
// vùng hiện (host không bao giờ phóng to nên vẫn đúng, chỉ mất phần "gần bằng thì giữ khung gốc").
inline Size SourceSize(const DisplayResolutionInfo* info, Size listed, bool macos, bool windows) {
  if (info && info->pixel_size) return {info->pixel_size->width, info->pixel_size->height};
  if (macos) return {};
  if (info && ValidDisplayResolution(info->current)) return {info->current.width, info->current.height};
  return windows ? listed : Size{};
}

inline double StreamScale(Size source, Size bound) {
  double scale = std::min(1.0, std::sqrt(kMaxStreamPixels / (double(source.width) * source.height)));
  if (Known(bound))
    scale = std::min({scale, double(bound.width) / source.width, double(bound.height) / source.height});
  return scale;
}

// Kích thước luồng mà host sẽ mã hoá với một giới hạn: giữ tỷ lệ, cạnh chẵn, không phóng to.
inline Size StreamSize(Size source, Size bound) {
  const double scale = StreamScale(source, bound);
  return {std::max(2, int(source.width * scale) & ~1), std::max(2, int(source.height * scale) & ~1)};
}

// Host làm tròn mỗi cạnh xuống số chẵn. Xin dư một pixel ở cạnh chẵn để sai số dấu phẩy động không
// kéo cạnh đó xuống thêm hai pixel; nhờ vậy luồng khớp vùng hình 1:1 và chữ không bị kéo giãn.
inline int RequestSide(int pixels) { return std::min(pixels | 1, 16383); }

// Số pixel mà một vùng thật sự cần. Vùng hình thường không cùng tỷ lệ với màn hình host nên có viền
// đen; viền không cần pixel nào. Cạnh vừa khít vùng giữ nguyên, cạnh còn lại lấy dư một pixel để phần
// lẻ của nó không kéo cả luồng nhỏ xuống.
inline Size Needed(const View& view) {
  if (!Known(view.source)) return view.area;
  const double full = StreamScale(view.source, {}), fitted = StreamScale(view.source, view.area);
  const bool native = fitted >= kFullSourceScale * full;
  const double scale = native ? full : fitted;
  const Size limit = native ? view.source : view.area;
  // Cạnh ra đúng số nguyên có thể tính thành 244.99999, nên cộng một chút trước khi lấy phần nguyên.
  const auto side = [&](int pixels, int most) { return std::min(most, int(pixels * scale + 1e-6) + 1); };
  return {side(view.source.width, limit.width), side(view.source.height, limit.height)};
}

// Giới hạn nhỏ nhất đủ cho mọi vùng đang hiện; {} là không giới hạn. nullopt khi không có vùng nào
// hiện: lúc đó không có gì để tính, nơi gọi giữ giới hạn cũ để khỏi dựng lại bộ mã hoá.
inline std::optional<Size> Bound(const std::vector<View>& views) {
  Size bound = kMinArea;
  bool visible = false;
  for (const auto& view : views) {
    if (!Known(view.area)) continue;
    visible = true;
    const auto needed = Needed(view);
    bound = {std::max(bound.width, needed.width), std::max(bound.height, needed.height)};
  }
  if (!visible) return std::nullopt;
  bound = {RequestSide(bound.width), RequestSide(bound.height)};
  // Giới hạn là hộp chung cho mọi màn hình của phiên. Nếu không cắt bớt luồng nào thì bỏ hẳn nó.
  const bool limited = std::any_of(views.begin(), views.end(), [&](const View& view) {
    return Known(view.area) && (!Known(view.source) ||
                                !(StreamSize(view.source, bound) == StreamSize(view.source, {})));
  });
  if (!limited) return Size{};
  return bound;
}

// Hai giới hạn có cho ra cùng kích thước luồng ở mọi vùng đang hiện hay không.
inline bool SameStreams(const std::vector<View>& views, Size left, Size right) {
  return left == right || std::all_of(views.begin(), views.end(), [&](const View& view) {
    return !Known(view.area) ||
        (Known(view.source) && StreamSize(view.source, left) == StreamSize(view.source, right));
  });
}

// Host cũ không báo nhận được kích thước thì nhận đúng tin v1 như trước, không có width/height.
inline void ApplyBound(PreviewSubscription& demand, bool host_accepts_size, Size bound) {
  if (!host_accepts_size) return;
  demand.version = 2;
  demand.width = bound.width;
  demand.height = bound.height;
}

class Limiter {
 public:
  using Clock = std::chrono::steady_clock;
  // Cần nhiều pixel hơn thì gửi sớm để chữ nét lại; cần ít hơn thì chờ lâu hơn vì chỉ để tiết kiệm.
  static constexpr auto kGrowDelay = std::chrono::milliseconds(250);
  static constexpr auto kShrinkDelay = std::chrono::milliseconds(1000);

  // reset: kết nối mới hoặc host vừa mất trạng thái, nên áp giới hạn hiện tại ngay.
  Size Update(const std::vector<View>& views, Clock::time_point now, bool reset = false) {
    const auto desired = Bound(views);
    if (reset) {
      applied_ = candidate_ = desired.value_or(applied_);
      changed_at_ = now;
      return applied_;
    }
    if (!desired || SameStreams(views, applied_, *desired)) {
      candidate_ = applied_;
      changed_at_ = now;
    } else if (!(candidate_ == *desired)) {
      candidate_ = *desired;
      changed_at_ = now;
    } else if (now - changed_at_ >= (Grows(views) ? kGrowDelay : kShrinkDelay)) {
      applied_ = candidate_;
    }
    return applied_;
  }

 private:
  bool Grows(const std::vector<View>& views) const {
    if (!Known(applied_)) return false;
    if (!Known(candidate_)) return true;
    return std::any_of(views.begin(), views.end(), [&](const View& view) {
      if (!Known(view.area)) return false;
      if (!Known(view.source))
        return candidate_.width > applied_.width || candidate_.height > applied_.height;
      return StreamSize(view.source, candidate_).width > StreamSize(view.source, applied_).width;
    });
  }

  Size applied_, candidate_;
  Clock::time_point changed_at_{};
};

}  // namespace crossdesk::session_viewport

#endif
