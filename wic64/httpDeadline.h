#pragma once

#include <stdint.h>

namespace WiC64 {
    // ESP-IDF 4.4 can issue many transport reads inside one HTTP read.
    // Scope the budget to this task and this response only.
    class HttpDeadline {
        const uint32_t start, budget;
        const HttpDeadline *previous;

        static const HttpDeadline *&active() {
            static thread_local const HttpDeadline *current = nullptr;
            return current;
        }

    public:
        HttpDeadline(uint32_t start, uint32_t budget)
            : start(start), budget(budget), previous(active()) { active() = this; }
        ~HttpDeadline() { active() = previous; }
        HttpDeadline(const HttpDeadline &) = delete;
        HttpDeadline &operator=(const HttpDeadline &) = delete;

        bool expired(uint32_t now) const { return now - start >= budget; }

        // Never forward an expired deadline as zero or an infinite wait.
        static bool limit(uint32_t now, int &timeout) {
            const HttpDeadline *d = active();
            if (!d) return true;
            if (d->expired(now)) return false;
            uint32_t left = d->budget - (now - d->start);
            if (timeout < 0 || uint32_t(timeout) > left) timeout = int(left);
            return true;
        }
    };
}
