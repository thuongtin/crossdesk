#ifndef CROSSDESK_PLATFORM_MACOS_GUI_RUNTIME_MAC_TEST_ACTIVATION_GUARD_H_
#define CROSSDESK_PLATFORM_MACOS_GUI_RUNTIME_MAC_TEST_ACTIVATION_GUARD_H_

namespace crossdesk {

// Chỉ gọi khi hồ sơ kiểm thử đang bật, trước khi SDL hay Slint tạo NSApplication.
// Từ đó mọi yêu cầu kích hoạt app (kể cả lời gọi activateIgnoringOtherApps mà winit
// tự làm khi khởi động) bị bỏ qua và app luôn ở chế độ accessory: cửa sổ test vẫn
// hiện và vẫn điều khiển được qua accessibility, nhưng không bao giờ lấy focus bàn
// phím hay chỗ trên Dock của app mà chủ máy đang dùng. Cửa sổ được hiện thì nổi lên
// trên cửa sổ của app khác (không lấy focus) để Slint vẽ được khung hình đầu tiên.
void SuppressAppActivationForTestProfile();

}  // namespace crossdesk

#endif
