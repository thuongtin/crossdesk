#ifndef CROSSDESK_GUI_RUNTIME_PARKED_UNDOS_H_
#define CROSSDESK_GUI_RUNTIME_PARKED_UNDOS_H_

#include <map>
#include <optional>
#include <string>
#include <utility>

namespace crossdesk {

// Windows không cho đổi chế độ màn hình trong lúc hiện màn hình khoá hay UAC. Một lần đổi phải quay lui đúng lúc đó
// được để dành ở đây tới khi desktop hiện lại; bỏ luôn thì các viewer còn lại phải xem cỡ của người đã rời đi. Nó
// không đứng trong hàng đợi lệnh, vì máy có thể khoá rất lâu mà các yêu cầu khác vẫn phải được trả lời.
template <typename Undo>
class ParkedUndos {
 public:
  // Màn hình đã có lần quay lui để dành thì giữ lần đầu: chỉ nó biết chế độ trước mọi lần đổi dở dang.
  void Park(const std::string& display_key, Undo undo) { parked_.try_emplace(display_key, std::move(undo)); }

  // Một yêu cầu khác vừa được nhận cho màn hình này, nên chế độ đang hiện là của người đó. Trả về lần quay lui bị
  // bỏ, vì chỉ nó biết chế độ trước khi màn hình đổi sang cái mà người đó được nhận.
  std::optional<Undo> Drop(const std::string& display_key) {
    auto found = parked_.extract(display_key);
    return found ? std::optional<Undo>(std::move(found.mapped())) : std::nullopt;
  }

  // Mọi viewer đã rời đi, host tự trả tất cả.
  void Clear() { parked_.clear(); }

  bool Empty() const { return parked_.empty(); }
  bool Holds(const std::string& display_key) const { return parked_.count(display_key) != 0; }

  // Lấy hết ra để quay lui. Lần nào lại gặp màn hình khoá thì được để dành lần nữa.
  std::map<std::string, Undo> Take() { return std::exchange(parked_, {}); }

 private:
  std::map<std::string, Undo> parked_;  // theo khoá định danh của màn hình
};

}  // namespace crossdesk

#endif  // CROSSDESK_GUI_RUNTIME_PARKED_UNDOS_H_
