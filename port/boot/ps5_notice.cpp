#include "ps5_notice.h"

#include "ps5_notice_text.h"

#include <rex/cvar.h>
#include <rex/ui/vulkan/presenter.h>

#include <algorithm>

namespace ps5 {

void FrameRateNotice::Update(rex::ui::Presenter& presenter, bool started) {
  presenter_ = &presenter;
  if (!started)
    return;
  const bool at60 = rex::cvar::GetFlagByName("frame_rate_limit") == "60";
  const auto now = std::chrono::steady_clock::now();
  if (!announced_ || at60 != at60_) {
    // Longer the first time: the game is still on its opening screens.
    until_ = now + std::chrono::seconds(announced_ ? 4 : 12);
    announced_ = true;
    at60_ = at60;
  }
  // Registered only while it shows: with a drawer the presenter paints from
  // this thread alone.
  const bool show = now < until_;
  if (show == shown_)
    return;
  shown_ = show;
  if (show)
    presenter.AddUIDrawerFromUIThread(this, 0);
  else
    presenter.RemoveUIDrawerFromUIThread(this);
}

void FrameRateNotice::Draw(rex::ui::UIDrawContext& context) {
  // The only presenter this program makes is the Vulkan one.
  auto& vulkan = static_cast<rex::ui::vulkan::VulkanUIDrawContext&>(context);
  auto& presenter = static_cast<rex::ui::vulkan::VulkanPresenter&>(*presenter_);
  const auto& dfn = presenter.vulkan_device()->functions();
  for (const NoticeRect& r : NoticeRects(context.render_target_width(),
                                         context.render_target_height(), at60_)) {
    VkClearAttachment attachment = {};
    attachment.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    attachment.colorAttachment = 0;
    attachment.clearValue.color = {{r.r, r.g, r.b, 1.0f}};
    VkClearRect rect = {};
    rect.rect.offset = {r.x, r.y};
    rect.rect.extent = {r.width, r.height};
    rect.layerCount = 1;
    dfn.vkCmdClearAttachments(vulkan.draw_command_buffer(), 1, &attachment, 1, &rect);
  }
}

}  // namespace ps5
