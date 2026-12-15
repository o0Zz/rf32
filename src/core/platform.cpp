#include "rf32/core/platform.h"

namespace rf32 {
namespace {

class NullLogger final : public LoggerInterface {
public:
    void log(LogLevel, const char *, va_list) override {}
    void log_buffer(const uint8_t *, size_t) override {}
};

class NullTimer final : public TimerInterface {
public:
    uint32_t now_ms() override { return 0; }
    uint32_t now_us() override { return 0; }
    void delay_ms(uint32_t) override {}
    void delay_us(uint32_t) override {}
};

struct PlatformState {
    NullLogger logger;
    NullTimer timer;
    LoggerInterface *active_logger{&logger};
    TimerInterface *active_timer{&timer};
};

// Function-local static: safe to use from other static constructors.
PlatformState &state() {
    static PlatformState instance;
    return instance;
}

}  // namespace

void set_logger(LoggerInterface *logger) {
    PlatformState &s = state();
    s.active_logger = logger ? logger : &s.logger;
}

LoggerInterface *get_logger() { return state().active_logger; }
LoggerInterface &null_logger() { return state().logger; }

void set_timer(TimerInterface *timer) {
    PlatformState &s = state();
    s.active_timer = timer ? timer : &s.timer;
}

TimerInterface *get_timer() { return state().active_timer; }
TimerInterface &null_timer() { return state().timer; }

uint32_t time_now_ms() { return get_timer()->now_ms(); }
uint32_t time_now_us() { return get_timer()->now_us(); }
uint32_t time_elapsed_ms(uint32_t start_ms) { return get_timer()->elapsed_ms(start_ms); }
void time_delay_ms(uint32_t ms) { get_timer()->delay_ms(ms); }
void time_delay_us(uint32_t us) { get_timer()->delay_us(us); }

void log_buffer(const uint8_t *buffer, size_t size) { get_logger()->log_buffer(buffer, size); }

void log_write(LogLevel level, const char *format, ...) {
    if (!format) {
        return;
    }
    va_list args;
    va_start(args, format);
    get_logger()->log(level, format, args);
    va_end(args);
}

}  // namespace rf32
