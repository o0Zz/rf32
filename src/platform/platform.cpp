#include "heater_lib/platform.h"

namespace heater_lib {
namespace {

class NullLogger final : public LoggerInterface {
   public:
    void log(LogLevel level, const char *format, va_list args) override {
        (void) level;
        (void) format;
        (void) args;
    }

    void log_buffer(const uint8_t *buffer, size_t size) override {
        (void) buffer;
        (void) size;
    }
};

class NullTimer final : public TimerInterface {
   public:
    uint32_t now_ms() override {
        return 0;
    }
    void delay_ms(uint32_t ms) override {
        (void) ms;
    }
    void delay_us(uint32_t us) override {
        (void) us;
    }
};

struct PlatformState {
    NullLogger logger;
    NullTimer timer;
    LoggerInterface *active_logger;
    TimerInterface *active_timer;

    PlatformState() : active_logger(&logger), active_timer(&timer) {}
};

PlatformState &state() {
    static PlatformState instance;
    return instance;
}

}  // namespace

void set_logger(LoggerInterface *logger) {
    auto &s = state();
    s.active_logger = logger ? logger : &s.logger;
}

LoggerInterface *get_logger() {
    return state().active_logger;
}

LoggerInterface &null_logger() {
    return state().logger;
}

void set_timer(TimerInterface *timer) {
    auto &s = state();
    s.active_timer = timer ? timer : &s.timer;
}

TimerInterface *get_timer() {
    return state().active_timer;
}

TimerInterface &null_timer() {
    return state().timer;
}

uint32_t time_now_ms() {
    return get_timer()->now_ms();
}

uint32_t time_elapsed_ms(uint32_t start_ms) {
    return get_timer()->elapsed_ms(start_ms);
}

void time_delay_ms(uint32_t ms) {
    get_timer()->delay_ms(ms);
}

void time_delay_us(uint32_t us) {
    get_timer()->delay_us(us);
}

void log_buffer(const uint8_t *buffer, size_t size) {
    get_logger()->log_buffer(buffer, size);
}

void log_write(LogLevel level, const char *format, ...) {
    if (!format) {
        return;
    }

    va_list args;
    va_start(args, format);
    get_logger()->log(level, format, args);
    va_end(args);
}

}  // namespace heater_lib
