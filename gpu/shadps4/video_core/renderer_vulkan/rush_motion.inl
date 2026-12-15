// Rush 2: keep the original frame step. Interpolate completed SDR frames on the draw queue.
void Presenter::RushFrames(Frame* frame, vk::CommandBuffer cmd) {
    static constexpr u32 shader[] =
#include "rush_motion.inc"
    ;
    auto dev=instance.GetDevice();
    using S=vk::ShaderStageFlagBits;
    using D=vk::DescriptorType;
    using L=vk::ImageLayout;
    using P=vk::PipelineStageFlagBits2;
    using A=vk::AccessFlagBits2;
    if (!rush_pipe) {
        std::array<vk::DescriptorSetLayoutBinding,6> bindings{};
        for (u32 i=0;i<6;i++)
            bindings[i]={i,i<2?D::eCombinedImageSampler:D::eStorageImage,1,S::eCompute};
        rush_set=Check<"rush descriptor layout">(dev.createDescriptorSetLayoutUnique({
            .flags=vk::DescriptorSetLayoutCreateFlagBits::ePushDescriptor,
            .bindingCount=6,.pBindings=bindings.data()}));
        vk::PushConstantRange range{S::eCompute,0,4};
        rush_layout=Check<"rush layout">(dev.createPipelineLayoutUnique({
            .setLayoutCount=1,.pSetLayouts=&rush_set.get(),.pushConstantRangeCount=1,.pPushConstantRanges=&range}));
        auto mod=CompileSPV(shader,dev);
        rush_pipe=Check<"rush motion pipeline">(dev.createComputePipelineUnique({},{
            .stage={.stage=S::eCompute,.module=mod,.pName="main"},.layout=*rush_layout}));
        dev.destroyShaderModule(mod);
        rush_sampler=Check<"rush linear sampler">(dev.createSamplerUnique({
            .magFilter=vk::Filter::eLinear,.minFilter=vk::Filter::eLinear,
            .addressModeU=vk::SamplerAddressMode::eClampToEdge,
            .addressModeV=vk::SamplerAddressMode::eClampToEdge,
            .addressModeW=vk::SamplerAddressMode::eClampToEdge}));
        std::printf("Rush: 4x motion interpolation active (SDR)\n");
    }
    const u32 w=frame->width,h=frame->height;
    const bool fresh=!rush_history.image || rush_history.width!=w || rush_history.height!=h;
    if (fresh) {
        if (rush_history.image) draw_scheduler.WaitSubmitted();
        RecreateFrame(&rush_history,w,h);
        DestroyGenerated(&rush_grid);
        rush_grid.width=(w+7)/8; rush_grid.height=(h+7)/8;
        EnsureGenerated(&rush_grid);
    }
    auto sync=[&] {
        const vk::MemoryBarrier2 b{.srcStageMask=P::eAllCommands,.srcAccessMask=A::eMemoryWrite|A::eMemoryRead,
            .dstStageMask=P::eAllCommands,.dstAccessMask=A::eMemoryWrite|A::eMemoryRead};
        cmd.pipelineBarrier2({.memoryBarrierCount=1,.pMemoryBarriers=&b});
    };
    auto discard=[&](vk::Image image) {
        const vk::ImageMemoryBarrier2 b{.srcStageMask=P::eAllCommands,.dstStageMask=P::eAllCommands,
            .dstAccessMask=A::eMemoryWrite,.oldLayout=L::eUndefined,.newLayout=L::eGeneral,
            .image=image,.subresourceRange={vk::ImageAspectFlagBits::eColor,0,1,0,1}};
        cmd.pipelineBarrier2({.imageMemoryBarrierCount=1,.pImageMemoryBarriers=&b});
    };
    sync();
    if (fresh) discard(rush_history.image);
    if (!fresh && rush_grid.generated[0].image) {
        EnsureGenerated(frame);
        if (!frame->generated[0].image) return;
        discard(rush_grid.generated[0].image);
        for(auto& out:frame->generated) discard(out.image);
        std::array<vk::DescriptorImageInfo,6> views{};
        views[0]={*rush_sampler,rush_history.image_view,L::eGeneral};
        views[1]={*rush_sampler,frame->image_view,L::eGeneral};
        views[2]={{},rush_grid.generated[0].view,L::eGeneral};
        for(u32 i=0;i<3;++i) views[i+3]={{},frame->generated[i].view,L::eGeneral};
        std::array<vk::WriteDescriptorSet,6> writes{};
        for(u32 i=0;i<6;++i) writes[i]={.dstBinding=i,.descriptorCount=1,
            .descriptorType=i<2?D::eCombinedImageSampler:D::eStorageImage,.pImageInfo=&views[i]};
        cmd.bindPipeline(vk::PipelineBindPoint::eCompute,*rush_pipe);
        cmd.pushDescriptorSetKHR(vk::PipelineBindPoint::eCompute,*rush_layout,0,writes);
        for(int pass=0;pass<2;++pass){
            cmd.pushConstants(*rush_layout,S::eCompute,0,4,&pass);
            cmd.dispatch(rush_grid.width,rush_grid.height,1);
            sync();
        }
        frame->generated_count=3;
    }
    const vk::ImageSubresourceLayers color{vk::ImageAspectFlagBits::eColor,0,0,1};
    const vk::ImageCopy region{.srcSubresource=color,.dstSubresource=color,.extent={w,h,1}};
    cmd.copyImage(frame->image,L::eGeneral,rush_history.image,L::eGeneral,region);
    sync();
}
