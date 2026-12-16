#ifndef CROSSDESK_TESTS_STANDALONE_RD_LOG_H_
#define CROSSDESK_TESTS_STANDALONE_RD_LOG_H_

// Thay rd_log.h thật khi scripts/verify/run_checks.py biên dịch test C++ không qua xmake: máy kiểm
// không có spdlog, còn test chỉ cần mã nguồn có log biên dịch được. Log bị bỏ hẳn: đối số chỉ bị
// biến thành chuỗi, không được tính.
#define CROSSDESK_STANDALONE_LOG(...) static_cast<void>(sizeof(#__VA_ARGS__))
#define LOG_TRACE(...) CROSSDESK_STANDALONE_LOG(__VA_ARGS__)
#define LOG_DEBUG(...) CROSSDESK_STANDALONE_LOG(__VA_ARGS__)
#define LOG_INFO(...) CROSSDESK_STANDALONE_LOG(__VA_ARGS__)
#define LOG_WARN(...) CROSSDESK_STANDALONE_LOG(__VA_ARGS__)
#define LOG_ERROR(...) CROSSDESK_STANDALONE_LOG(__VA_ARGS__)
#define LOG_FATAL(...) CROSSDESK_STANDALONE_LOG(__VA_ARGS__)

#endif
