// Kiểm DisplayKeeper và StreamDisplayIndex: viewer giữ màn hình đã chọn qua lúc nối lại, nhưng
// host chỉ có một luồng chụp chung cho mọi viewer, nên không được giành màn hình mà một viewer
// khác vừa chọn. Phần đầu là các ca đặt tay, phần sau là thuộc tính theo seed.

#ifndef CROSSDESK_TESTS_DISPLAY_KEEPER_CHECKS_H_
#define CROSSDESK_TESTS_DISPLAY_KEEPER_CHECKS_H_

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "gui/runtime/session_resume.h"

namespace display_keeper_checks {

using crossdesk::auto_resume::DisplayKeeper;
using crossdesk::auto_resume::kNoHostFrame;
using crossdesk::auto_resume::kUnlabeledHostStream;
using crossdesk::auto_resume::StreamDisplayIndex;

struct FakeDisplay {
  std::string name;
};
using Displays = std::vector<FakeDisplay>;

inline bool Check(bool condition, const std::string& message) {
  if (!condition) std::cerr << "FAIL: " << message << '\n';
  return condition;
}

// splitmix64: cùng seed cho cùng dãy trên mọi trình biên dịch, khác với <random>.
struct SeededRng {
  uint64_t state;
  uint64_t Next() {
    uint64_t z = (state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
  }
  int Range(int low, int high) {
    return low + static_cast<int>(Next() % static_cast<uint64_t>(high - low + 1));
  }
};

inline bool StreamNamesMapToDisplays() {
  bool ok = Check(StreamDisplayIndex("Display1") == 0 && StreamDisplayIndex("Display2") == 1 &&
                      StreamDisplayIndex("Display12") == 11,
                  "Display<N> must map to display index N - 1");
  for (const char* name : {"", "Display", "Display0", "Display01", "Display1x", "Display-1",
                           "display1", "Display99999", "control_data", "video"})
    ok &= Check(StreamDisplayIndex(name) == kUnlabeledHostStream,
                std::string("read a display index from stream \"") + name + "\"");
  return ok;
}

inline bool KeeperRestoresDisplay() {
  DisplayKeeper keeper;
  const Displays two = {{"Left"}, {"Right"}};
  const Displays three = {{"Left"}, {"Center"}, {"Right"}};
  constexpr int none = kNoHostFrame;
  bool ok = Check(keeper.Observe(Displays{}, 0, none) == -1 && keeper.Observe(two, 0, 0) == -1,
                  "first connection asked for a display");
  ok &= Check(keeper.Observe(two, 1, 1) == -1, "a user choice must only be remembered");
  // Mất kết nối: danh sách trống và dòng kẹp đưa lựa chọn về 0.
  ok &= Check(keeper.Observe(Displays{}, 1, none) == -1 && keeper.Observe(Displays{}, 0, none) == -1,
              "asked for a display while disconnected");
  // Danh sách về trước khung hình đầu tiên: chưa biết host đang chiếu màn hình nào.
  ok &= Check(keeper.Observe(two, 0, none) == -1, "asked before the host showed its display");
  ok &= Check(keeper.Observe(two, 0, 0) == 1, "reconnected viewer lost the selected display");
  ok &= Check(keeper.Observe(two, 0, 0) == 1, "request dropped before it was sent");
  keeper.Done();
  ok &= Check(keeper.Observe(two, 1, 1) == -1, "asked twice for the same display");
  // Blip tự hồi: host vẫn chiếu màn hình đã giữ, viewer chỉ cần chọn lại tab đó.
  keeper.Observe(Displays{}, 0, none);
  ok &= Check(keeper.Observe(two, 0, 1) == 1, "viewer did not follow the display the host still shows");
  keeper.Done();
  // Viewer khác đã chọn màn hình khác trong lúc mất kết nối: không giành lại, kể cả khi về sau
  // host quay về màn hình mặc định.
  keeper.Observe(three, 1, 1);
  keeper.Observe(Displays{}, 0, none);
  ok &= Check(keeper.Observe(three, 0, 2) == -1, "took the host display back from another viewer");
  ok &= Check(keeper.Observe(three, 0, 0) == -1, "request outlived the other viewer's choice");
  // Host cũ không đặt số màn hình vào tên luồng: không biết host đang ở đâu thì không đổi.
  keeper.Observe(three, 1, 1);
  keeper.Observe(Displays{}, 0, none);
  ok &= Check(keeper.Observe(three, 0, kUnlabeledHostStream) == -1, "switched an unlabeled host stream");
  // Người dùng chọn tab khác trong lúc chờ khung đầu tiên: lựa chọn mới thắng và được nhớ.
  keeper.Observe(three, 1, 1);
  keeper.Observe(Displays{}, 0, none);
  ok &= Check(keeper.Observe(three, 0, none) == -1 && keeper.Observe(three, 2, none) == -1 &&
                  keeper.Observe(three, 2, 0) == -1,
              "overrode a display the user picked after reconnecting");
  keeper.Observe(Displays{}, 0, none);
  ok &= Check(keeper.Observe(three, 0, 0) == 2, "forgot the display picked after reconnecting");
  keeper.Done();
  // Host khởi động lại với thứ tự khác: đi theo tên, không theo chỉ số.
  keeper.Observe(two, 1, 1);
  keeper.Observe(Displays{}, 0, none);
  ok &= Check(keeper.Observe(three, 0, 0) == 2, "kept display was not found by name");
  keeper.Done();
  keeper.Observe(three, 2, 2);
  keeper.Observe(Displays{}, 0, none);
  ok &= Check(keeper.Observe(Displays{{"Left"}}, 0, 0) == -1, "asked for an unplugged display");
  ok &= Check(keeper.Observe(two, 0, 0) == -1, "request outlived its outage");
  // Host không đặt tên màn hình: chỉ dựa vào chỉ số.
  DisplayKeeper unnamed;
  unnamed.Observe(Displays{{""}, {""}}, 1, 1);
  unnamed.Observe(Displays{}, 0, none);
  ok &= Check(unnamed.Observe(Displays{{""}, {""}}, 0, 0) == 1, "unnamed display lost");
  unnamed.Done();
  unnamed.Observe(Displays{{"A"}, {""}, {""}}, 2, 2);
  unnamed.Observe(Displays{}, 0, none);
  ok &= Check(unnamed.Observe(Displays{{"A"}, {""}}, 0, 0) == -1, "matched a display by an empty name");
  return ok;
}

// Thuộc tính của DisplayKeeper qua chuỗi khung UI ngẫu nhiên: người dùng chọn màn hình, mất kết
// nối (danh sách trống), host quay lại với bố cục khác và luồng chính đang ở một màn hình bất kỳ
// (mặc định, màn hình đã giữ, màn hình viewer khác chọn, hoặc tên luồng của host cũ), khung hình
// đầu tiên đến sớm hay muộn vài nhịp. Oracle chỉ dựa vào tên và chỉ số người dùng đã chọn ngay
// trước khi mất kết nối và màn hình host đang chiếu, không đọc trạng thái bên trong keeper.
inline bool KeeperProperty(uint64_t seed) {
  SeededRng rng{seed * 0x9E3779B97F4A7C15ull + 3};
  const bool unnamed = rng.Range(0, 99) < 20;
  auto topology = [&] {
    std::array<std::string, 4> names = {"A", "B", "C", "D"};
    for (int i = 3; i > 0; --i) std::swap(names[i], names[rng.Range(0, i)]);
    Displays next;
    for (int i = 0, count = rng.Range(1, 4); i < count; ++i)
      next.push_back({unnamed ? std::string() : names[i]});
    return next;
  };
  DisplayKeeper keeper;
  Displays list;
  int selected = 0;
  bool had_list = false, outage = false, pending = false;
  int kept_index = -1, expected = -1, connecting = 0;
  int host = kNoHostFrame, host_plan = kNoHostFrame, host_delay = 0;
  std::string kept_name;
  for (int step = 0; step < 80; ++step) {
    const int roll = rng.Range(0, 99);
    if (list.empty()) {
      if (roll < 40) {
        list = topology();
        const int count = static_cast<int>(list.size());
        connecting = rng.Range(0, 2);
        pending = outage;
        expected = -1;
        for (int i = 0; pending && i < count; ++i)
          if (unnamed ? i == kept_index : list[i].name == kept_name) expected = i;
        const int pick = rng.Range(0, 99);
        host_plan = pick < 40 ? 0
                  : pick < 60 ? std::max(expected, 0)
                  : pick < 85 ? rng.Range(0, count - 1)
                              : kUnlabeledHostStream;
        host_delay = rng.Range(0, 2);
        outage = false;
      }
    } else if (connecting == 0 && roll < 25) {
      selected = rng.Range(0, static_cast<int>(list.size()) - 1);
    } else if (roll < 40) {
      // Mất kết nối lần nữa trước khi kịp xin lại: vẫn giữ màn hình của lần trước.
      if (!pending) {
        kept_index = selected;
        kept_name = list[selected].name;
      }
      list.clear();
      host = kNoHostFrame;
      outage = had_list;
    }
    if (!list.empty() && host == kNoHostFrame) {
      if (host_delay == 0) host = host_plan;
      else --host_delay;
    }
    // Chỉ xin lại màn hình đã giữ (khác màn hình mặc định) khi người dùng chưa chọn tab khác và
    // host đang chiếu màn hình mặc định hoặc chính màn hình đó; chưa có khung nào thì chờ.
    int want = -1;
    bool wait = false;
    if (pending && !list.empty() && expected > 0 && selected == 0) {
      if (host == kNoHostFrame) wait = true;
      else if (host == 0 || host == expected) want = expected;
    }
    // Một khung UI, đúng thứ tự của SyncStreamDisplayTabs.
    const int restore = keeper.Observe(list, selected, host);
    if (selected >= static_cast<int>(list.size())) selected = 0;
    if (!list.empty()) had_list = true;
    if (restore != want) {
      std::cerr << "seed " << seed << " step " << step << ": keeper asked for " << restore
                << ", expected " << want << " (host shows " << host << ")\n";
      return false;
    }
    if (!list.empty() && want < 0 && !wait) pending = false;  // không có gì để xin lại
    if (connecting > 0) {
      --connecting;  // chưa Connected: yêu cầu chờ khung sau
      continue;
    }
    if (restore >= 0) {
      selected = restore;
      keeper.Done();
    }
    if (!list.empty() && !wait) pending = false;
  }
  return true;
}

}  // namespace display_keeper_checks

#endif
