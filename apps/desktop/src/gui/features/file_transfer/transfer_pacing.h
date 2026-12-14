#ifndef CROSSDESK_GUI_TRANSFER_PACING_H_
#define CROSSDESK_GUI_TRANSFER_PACING_H_

// Nối TransferPacer với file_transfer::Session cho worker gửi file trong phiên. Đoạn nối nằm
// riêng ở đây (không nằm trong file_transfer_manager.cpp) để transfer_pacer_test chạy đúng mã
// này với Session thật và đồng hồ giả lập.

#include <cstdint>
#include <string>

#include "file_transfer_core.h"
#include "transfer_pacer.h"

namespace crossdesk::file_transfer {

// Gọi sau Start và trước lần Pump đầu tiên: Pump đầu có thể gửi tới tám chunk, nên trần phải có
// sẵn từ trước. Khi hàng đợi chuyển sang máy khác thì pacer học lại từ đầu, vì đường mạng khác.
inline void StartPacedFile(TransferPacer& pacer, std::string& paced_remote, const std::string& remote,
                           Session& session, int64_t now_ms) {
  if (paced_remote != remote) {
    pacer = TransferPacer();
    paced_remote = remote;
  }
  pacer.BeginFile(now_ms);
  session.SetWindowCap(pacer.window(), pacer.chunk());
}

// Gọi sau mỗi lần Pump với Snapshot vừa lấy. Trả về true khi trạng thái nghẽn vừa đổi, để bên gọi
// ghi một dòng log thay vì ghi mỗi vòng.
inline bool PaceSend(TransferPacer& pacer, Session& session, const SendState& progress, int64_t now_ms) {
  const bool was_congested = pacer.congested();
  pacer.OnProgress(progress.sent, progress.acknowledged, now_ms);
  session.SetWindowCap(pacer.window(), pacer.chunk());
  return pacer.congested() != was_congested;
}

}  // namespace crossdesk::file_transfer

#endif  // CROSSDESK_GUI_TRANSFER_PACING_H_
