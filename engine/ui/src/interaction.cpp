// Resolves visible buttons by explicit navigation order and declaration-order hit testing.
// Cancellation epochs preserve the ordering of clicks and focus loss within one fixed step.
#include <algorithm>
#include <somnium/ui/interaction.hpp>

namespace somnium::ui {
namespace {
bool visible(const Button& button, core::Extent2D extent) {
    const auto rect = button.rect;
    return rect.width > 0 && rect.height > 0 && rect.x < static_cast<std::int64_t>(extent.width) &&
           rect.y < static_cast<std::int64_t>(extent.height) &&
           static_cast<std::int64_t>(rect.x) + rect.width > 0 &&
           static_cast<std::int64_t>(rect.y) + rect.height > 0;
}
ButtonId hit(std::span<const Button> buttons, const input::Pointer& pointer,
             core::Extent2D extent) {
    const auto& position = pointer.position;
    if (!position.present || position.extent.width == 0 || position.extent.height == 0)
        return 0;
    const double x = static_cast<double>(position.x) * extent.width / position.extent.width;
    const double y = static_cast<double>(position.y) * extent.height / position.extent.height;
    if (x < 0 || y < 0 || x >= extent.width || y >= extent.height)
        return 0;
    for (auto item = buttons.rbegin(); item != buttons.rend(); ++item)
        if (contains(item->rect, x, y))
            return item->id;
    return 0;
}
} // namespace
Result<Interaction> interact(std::span<const Button> buttons, ControlState& state,
                             const input::State& input, Controls controls,
                             core::Extent2D framebuffer) {
    const auto invalid = [] {
        return tl::unexpected(
            Error{ErrorCode::InvalidArgument, "Invalid UI buttons, controls or extent"});
    };
    if (!core::validScreenExtent(framebuffer) || buttons.size() > core::kMaxUiButtons)
        return invalid();
    const std::array actions{controls.previous, controls.next, controls.activate, controls.click};
    for (std::size_t i = 0; i < actions.size(); ++i) {
        if (actions[i].value >= input.actions.size())
            return invalid();
        for (std::size_t j = 0; j < i; ++j)
            if (actions[i] == actions[j])
                return invalid();
    }
    for (std::size_t i = 0; i < buttons.size(); ++i) {
        if (buttons[i].id == 0 || !core::validPixelRect(buttons[i].rect))
            return invalid();
        for (std::size_t j = 0; j < i; ++j)
            if (buttons[i].id == buttons[j].id || buttons[i].order == buttons[j].order)
                return invalid();
    }
    const auto find = [&](ButtonId id) -> const Button* {
        for (const auto& button : buttons)
            if (button.id == id && visible(button, framebuffer))
                return &button;
        return nullptr;
    };
    auto candidate = state;
    Interaction result;
    const auto move = [&](int direction) {
        const auto* current = find(candidate.selected);
        const Button* nearest = nullptr;
        const Button* wrap = nullptr;
        for (const auto& button : buttons) {
            if (!visible(button, framebuffer))
                continue;
            if (!wrap || (direction > 0 ? button.order < wrap->order : button.order > wrap->order))
                wrap = &button;
            if (current &&
                (direction > 0 ? button.order > current->order : button.order < current->order) &&
                (!nearest ||
                 (direction > 0 ? button.order < nearest->order : button.order > nearest->order)))
                nearest = &button;
        }
        candidate.selected = nearest ? nearest->id : wrap ? wrap->id : 0;
    };
    const auto activate = [&](ButtonId id) {
        if (!id)
            return true;
        if (result.count == result.activated.size())
            return false;
        result.activated[result.count++] = id;
        return true;
    };
    if (!find(candidate.selected))
        move(1);
    if (!find(candidate.armed))
        candidate.armed = 0;
    result.hovered = hit(buttons, input.pointer, framebuffer);
    if (input.pointerChanged && result.hovered)
        candidate.selected = result.hovered;
    bool navigated = false;
    for (const auto& edge : input.transitions) {
        if (candidate.armed && candidate.armedCancellation != edge.pointer.cancellation)
            candidate.armed = 0;
        if (edge.action == controls.click) {
            const auto target = hit(buttons, edge.pointer, framebuffer);
            if (edge.down) {
                candidate.armed = target;
                candidate.armedCancellation = edge.pointer.cancellation;
                if (target)
                    candidate.selected = target;
            } else {
                if (target && candidate.armed == target && !activate(target))
                    return tl::unexpected(
                        Error{ErrorCode::CapacityExceeded, "UI activation capacity exceeded"});
                candidate.armed = 0;
            }
        } else if (edge.down &&
                   (edge.action == controls.previous || edge.action == controls.next)) {
            move(edge.action == controls.next ? 1 : -1);
            navigated = true;
        } else if (edge.down && edge.action == controls.activate && !activate(candidate.selected))
            return tl::unexpected(
                Error{ErrorCode::CapacityExceeded, "UI activation capacity exceeded"});
    }
    if (candidate.armedCancellation != input.pointer.cancellation)
        candidate.armed = 0;
    const int direction =
        int(input.action(controls.next).held) - int(input.action(controls.previous).held);
    if (!direction || navigated || candidate.repeatDirection != direction) {
        candidate.repeatDirection = direction;
        candidate.repeatSteps = 0;
    } else {
        candidate.repeatSteps = std::min(candidate.repeatSteps,
                                         core::kUiRepeatDelaySteps + core::kUiRepeatIntervalSteps);
        ++candidate.repeatSteps;
        if (candidate.repeatSteps == core::kUiRepeatDelaySteps ||
            candidate.repeatSteps >= core::kUiRepeatDelaySteps + core::kUiRepeatIntervalSteps) {
            move(direction);
            candidate.repeatSteps = core::kUiRepeatDelaySteps;
        }
    }
    state = candidate;
    return result;
}
} // namespace somnium::ui
