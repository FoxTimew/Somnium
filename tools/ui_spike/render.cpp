// Native SDL GPU experiment, deliberately independent of all engine modules.
// Reads baked coverage and draw rectangles; only the Python oracle decides acceptance.
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_properties.h>
#include <nlohmann/json.hpp>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {
using Json = nlohmann::json;
using Float4 = std::array<float, 4>;
void require(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "%s: %s\n", message, SDL_GetError());
        std::exit(1);
    }
}
Json readJson(const std::filesystem::path& path) {
    std::ifstream file(path);
    require(file.good(), "read JSON");
    return Json::parse(file);
}
std::vector<Uint8> readBytes(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    require(file.good(), "read bytes");
    return {std::istreambuf_iterator<char>(file), {}};
}
SDL_GPUShader* shader(SDL_GPUDevice* device, const std::filesystem::path& root, bool vertex,
                      SDL_GPUShaderFormat format) {
    const std::string stem = vertex ? "uiVertex.vsMain.vert" : "uiFragment.psMain.frag";
    const auto manifest = readJson(root / (stem + ".json"));
    const auto artifact =
        manifest.at("formats").at(format == SDL_GPU_SHADERFORMAT_DXIL ? "dxil" : "spirv");
    const auto code = readBytes(root / artifact.at("file").get<std::string>());
    SDL_GPUShaderCreateInfo info{};
    info.code = code.data();
    info.code_size = code.size();
    info.format = format;
    info.entrypoint = vertex ? "vsMain" : "psMain";
    info.stage = vertex ? SDL_GPU_SHADERSTAGE_VERTEX : SDL_GPU_SHADERSTAGE_FRAGMENT;
    info.num_uniform_buffers = manifest.at("counts").at("uniform_buffers");
    info.num_samplers = manifest.at("counts").at("samplers");
    require(info.num_uniform_buffers == 1 && info.num_samplers == (vertex ? 0U : 1U),
            "shader layout");
    auto* result = SDL_CreateGPUShader(device, &info);
    require(result != nullptr, "create shader");
    return result;
}
SDL_GPUTexture* texture(SDL_GPUDevice* device, SDL_GPUTextureFormat format,
                        SDL_GPUTextureUsageFlags usage, Uint32 width, Uint32 height) {
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = format;
    info.usage = usage;
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = info.num_levels = 1;
    const auto properties = SDL_CreateProperties();
    require(properties != 0, "texture properties");
    require(SDL_SetFloatProperty(properties, SDL_PROP_GPU_TEXTURE_CREATE_D3D12_CLEAR_A_FLOAT, 1),
            "optimized clear alpha");
    info.props = properties;
    auto* result = SDL_CreateGPUTexture(device, &info);
    SDL_DestroyProperties(properties);
    require(result != nullptr, "create texture");
    return result;
}
} // namespace

int main(int argc, char** argv) {
    require(argc == 5, "usage: spike_ui backend shaders fixture-directory output");
    const std::string backend(argv[1]);
    const std::filesystem::path fixture(argv[3]), output(argv[4]);
    std::filesystem::create_directories(output);
    const auto description = readJson(fixture / "draws.json");
    const auto bytes = readBytes(fixture / "atlas.r8");
    const Uint32 aw = description.at("atlas_width"), ah = description.at("atlas_height");
    require(bytes.size() == aw * ah, "atlas size");
    require(SDL_Init(SDL_INIT_VIDEO), "SDL video");
    const auto format =
        backend == "direct3d12" ? SDL_GPU_SHADERFORMAT_DXIL : SDL_GPU_SHADERFORMAT_SPIRV;
    auto* device = SDL_CreateGPUDevice(format, true, backend.c_str());
    require(device != nullptr, "GPU device");
    Json report = {{"version", 1},
                   {"backend", backend},
                   {"device", SDL_GetStringProperty(SDL_GetGPUDeviceProperties(device),
                                                    SDL_PROP_GPU_DEVICE_NAME_STRING, "unknown")},
                   {"images", Json::array()}};
    auto* vertex = shader(device, argv[2], true, format);
    auto* fragment = shader(device, argv[2], false, format);
    auto* atlas =
        texture(device, SDL_GPU_TEXTUREFORMAT_R8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER, aw, ah);
    SDL_GPUSamplerCreateInfo samplerInfo{};
    samplerInfo.address_mode_u = samplerInfo.address_mode_v = samplerInfo.address_mode_w =
        SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    auto* sampler = SDL_CreateGPUSampler(device, &samplerInfo);
    require(sampler != nullptr, "sampler");
    const SDL_GPUTransferBufferCreateInfo uploadInfo{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, aw * ah,
                                                     0};
    auto* upload = SDL_CreateGPUTransferBuffer(device, &uploadInfo);
    require(upload != nullptr, "upload buffer");
    auto* mapping = SDL_MapGPUTransferBuffer(device, upload, false);
    require(mapping != nullptr, "map upload");
    std::memcpy(mapping, bytes.data(), bytes.size());
    SDL_UnmapGPUTransferBuffer(device, upload);
    auto* command = SDL_AcquireGPUCommandBuffer(device);
    require(command != nullptr, "upload command");
    auto* copy = SDL_BeginGPUCopyPass(command);
    require(copy != nullptr, "upload pass");
    const SDL_GPUTextureTransferInfo transfer{upload, 0, aw, ah};
    const SDL_GPUTextureRegion region{atlas, 0, 0, 0, 0, 0, aw, ah, 1};
    SDL_UploadToGPUTexture(copy, &transfer, &region, false);
    SDL_EndGPUCopyPass(copy);
    require(SDL_SubmitGPUCommandBuffer(command), "submit atlas");
    for (const auto& screen : description.at("screens")) {
        const Uint32 width = screen.at("width"), height = screen.at("height");
        for (const int mode : {0, 1, 2}) {
            const bool srgb = mode != 0;
            const bool intermediate = mode == 2;
            SDL_GPUColorTargetDescription color{};
            color.format = intermediate ? SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT
                           : srgb       ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB
                                        : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
            auto& blend = color.blend_state;
            blend.enable_blend = true;
            blend.src_color_blendfactor = blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            blend.dst_color_blendfactor = blend.dst_alpha_blendfactor =
                SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            blend.color_blend_op = blend.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
            SDL_GPUGraphicsPipelineCreateInfo pipelineInfo{};
            pipelineInfo.vertex_shader = vertex;
            pipelineInfo.fragment_shader = fragment;
            pipelineInfo.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            pipelineInfo.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            pipelineInfo.target_info.color_target_descriptions = &color;
            pipelineInfo.target_info.num_color_targets = 1;
            auto* pipeline = SDL_CreateGPUGraphicsPipeline(device, &pipelineInfo);
            require(pipeline != nullptr, "premultiplied pipeline");
            auto* target = texture(device, color.format,
                                   SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER,
                                   width, height);
            auto* resolved = intermediate
                                 ? texture(device, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB,
                                           SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, width, height)
                                 : target;
            const SDL_GPUTransferBufferCreateInfo downloadInfo{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD,
                                                               width * height * 4, 0};
            auto* download = SDL_CreateGPUTransferBuffer(device, &downloadInfo);
            require(download != nullptr, "download buffer");
            command = SDL_AcquireGPUCommandBuffer(device);
            require(command != nullptr, "render command");
            SDL_GPUColorTargetInfo targetInfo{};
            targetInfo.texture = target;
            targetInfo.clear_color = {0, 0, 0, 1};
            targetInfo.load_op = SDL_GPU_LOADOP_CLEAR;
            targetInfo.store_op = SDL_GPU_STOREOP_STORE;
            auto* pass = SDL_BeginGPURenderPass(command, &targetInfo, 1, nullptr);
            require(pass != nullptr, "render pass");
            SDL_BindGPUGraphicsPipeline(pass, pipeline);
            const SDL_GPUTextureSamplerBinding binding{atlas, sampler};
            SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
            for (const auto& draw : screen.at("draws")) {
                const auto rect = draw.at("rect").get<Float4>();
                const std::array vertexData = {
                    rect, Float4{static_cast<float>(width), static_cast<float>(height), 0, 0}};
                const std::array fragmentData = {
                    rect, draw.at("texels").get<Float4>(), draw.at("color").get<Float4>(),
                    Float4{static_cast<float>(aw), static_cast<float>(ah), 0, 0}};
                static_assert(sizeof(vertexData) == 32 && sizeof(fragmentData) == 64);
                SDL_PushGPUVertexUniformData(command, 0, vertexData.data(), sizeof(vertexData));
                SDL_PushGPUFragmentUniformData(command, 0, fragmentData.data(),
                                               sizeof(fragmentData));
                SDL_DrawGPUPrimitives(pass, 6, 1, 0, 0);
            }
            SDL_EndGPURenderPass(pass);
            if (intermediate) {
                SDL_GPUBlitInfo blit{};
                blit.source = {target, 0, 0, 0, 0, width, height};
                blit.destination = {resolved, 0, 0, 0, 0, width, height};
                blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
                blit.filter = SDL_GPU_FILTER_NEAREST;
                SDL_BlitGPUTexture(command, &blit);
            }
            copy = SDL_BeginGPUCopyPass(command);
            require(copy != nullptr, "download pass");
            const SDL_GPUTextureRegion targetRegion{resolved, 0, 0, 0, 0, 0, width, height, 1};
            const SDL_GPUTextureTransferInfo destination{download, 0, width, height};
            SDL_DownloadFromGPUTexture(copy, &targetRegion, &destination);
            SDL_EndGPUCopyPass(copy);
            auto* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
            require(fence && SDL_WaitForGPUFences(device, true, &fence, 1), "wait readback");
            SDL_ReleaseGPUFence(device, fence);
            const auto* pixels =
                static_cast<const char*>(SDL_MapGPUTransferBuffer(device, download, false));
            require(pixels != nullptr, "map readback");
            const auto name = std::to_string(width) + (intermediate ? "-float-srgb"
                                                       : srgb       ? "-srgb"
                                                                    : "-linear");
            std::ofstream file(output / (name + ".rgba"), std::ios::binary);
            file.write(pixels, static_cast<std::streamsize>(width * height * 4));
            require(file.good(), "write readback");
            SDL_UnmapGPUTransferBuffer(device, download);
            report["images"].push_back({{"name", name},
                                        {"width", width},
                                        {"height", height},
                                        {"srgb", srgb},
                                        {"intermediate", intermediate},
                                        {"required", mode != 1}});
            SDL_ReleaseGPUTransferBuffer(device, download);
            if (intermediate) {
                SDL_ReleaseGPUTexture(device, resolved);
            }
            SDL_ReleaseGPUTexture(device, target);
            SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
        }
    }
    SDL_ReleaseGPUTransferBuffer(device, upload);
    SDL_ReleaseGPUSampler(device, sampler);
    SDL_ReleaseGPUTexture(device, atlas);
    SDL_ReleaseGPUShader(device, vertex);
    SDL_ReleaseGPUShader(device, fragment);
    SDL_DestroyGPUDevice(device);
    SDL_Quit();
    std::ofstream file(output / "device.json");
    file << report.dump(2) << '\n';
    require(file.good(), "write device report");
}
