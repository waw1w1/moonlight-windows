#pragma once

namespace StreamStart {
enum class Action { Launch, Resume, Replace, Reject };

constexpr Action decide(int target, int running, int confirmed, bool resumeOnly)
{
    if (target <= 0) return Action::Reject;
    if (confirmed != 0)
        return confirmed != target && running == confirmed ? Action::Replace : Action::Reject;
    if (running == target) return Action::Resume;
    return !resumeOnly && running == 0 ? Action::Launch : Action::Reject;
}
}
