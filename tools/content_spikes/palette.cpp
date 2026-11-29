// Proves the bounded palette path without changing the gpu module.
// Every pixel is checked analytically, including the last joint and mirrored draws.
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_properties.h>
#include <nlohmann/json.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {
void require(bool condition, const char* operation) {
    if (!condition) {
        std::fprintf(stderr, "%s: %s\n", operation, SDL_GetError());
        std::exit(1);
    }
}
using Matrix = std::array<float, 16>;
Matrix identity() {
    return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
}
struct Vertex {
    std::array<float, 3> position;
    std::array<std::uint16_t, 4> joints = {0, 1, 2, 63};
    std::array<float, 4> weights = {0.25F, 0.25F, 0.25F, 0.25F};
};
struct DrawData {
    Matrix world;
    std::array<float, 4> tint;
};
SDL_GPUShader* shader(SDL_GPUDevice* device, const std::filesystem::path& directory,
                      const char* name, bool vertex, SDL_GPUShaderFormat format) {
    const std::string stem = std::string(name) + (vertex ? ".vsMain.vert" : ".psMain.frag");
    std::ifstream manifestFile(directory / (stem + ".json"));
    require(manifestFile.good(), "shader manifest");
    const auto manifest = nlohmann::json::parse(manifestFile);
    const auto kind = format == SDL_GPU_SHADERFORMAT_DXIL ? "dxil" : "spirv";
    const auto artifact = manifest.at("formats").at(kind);
    std::ifstream binary(directory / artifact.at("file").get<std::string>(), std::ios::binary);
    require(binary.good(), "offline shader");
    const std::vector<Uint8> code{std::istreambuf_iterator<char>(binary), {}};
    SDL_GPUShaderCreateInfo info{};
    info.code = code.data();
    info.code_size = code.size();
    info.entrypoint = vertex ? "vsMain" : "psMain";
    info.format = format;
    info.stage = vertex ? SDL_GPU_SHADERSTAGE_VERTEX : SDL_GPU_SHADERSTAGE_FRAGMENT;
    info.num_uniform_buffers = manifest.at("counts").at("uniform_buffers").get<Uint32>();
    require(info.num_uniform_buffers == (vertex ? 3U : 0U), "dense uniform reflection");
    auto* result = SDL_CreateGPUShader(device, &info);
    require(result != nullptr, "create shader");
    return result;
}
} // namespace

int main(int argc, char** argv) {
    require(argc == 4, "usage: spike_palette backend shader-directory output-directory");
    const std::string backend = argv[1];
    require(backend == "vulkan" || backend == "direct3d12", "required backend");
    const std::filesystem::path output = argv[3];
    std::filesystem::create_directories(output);
    require(SDL_Init(SDL_INIT_VIDEO), "video init");
    const auto format =
        backend == "direct3d12" ? SDL_GPU_SHADERFORMAT_DXIL : SDL_GPU_SHADERFORMAT_SPIRV;
    auto* device = SDL_CreateGPUDevice(format, true, backend.c_str());
    require(device != nullptr, "create GPU device");
    const auto properties = SDL_GetGPUDeviceProperties(device);
    nlohmann::json report = {
        {"version", 1},
        {"backend", backend},
        {"device", SDL_GetStringProperty(properties, SDL_PROP_GPU_DEVICE_NAME_STRING, "unknown")},
        {"palette_joints", 64},
        {"palette_bytes_per_draw", 4096},
        {"uniform_slots", 3},
        {"vertex_stride", sizeof(Vertex)},
        {"images", nlohmann::json::array()}};
    auto* vertex = shader(device, argv[2], "paletteVertex", true, format);
    auto* fragment = shader(device, argv[2], "paletteFragment", false, format);
    const SDL_GPUVertexBufferDescription binding{0, sizeof(Vertex), SDL_GPU_VERTEXINPUTRATE_VERTEX,
                                                 0};
    const std::array attributes = {
        SDL_GPUVertexAttribute{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
                               offsetof(Vertex, position)},
        SDL_GPUVertexAttribute{1, 0, SDL_GPU_VERTEXELEMENTFORMAT_USHORT4, offsetof(Vertex, joints)},
        SDL_GPUVertexAttribute{2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4,
                               offsetof(Vertex, weights)}};
    SDL_GPUColorTargetDescription color{};
    color.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    SDL_GPUGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.vertex_shader = vertex;
    pipelineInfo.fragment_shader = fragment;
    pipelineInfo.vertex_input_state = {&binding, 1, attributes.data(), 3};
    pipelineInfo.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pipelineInfo.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
    pipelineInfo.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    pipelineInfo.target_info.color_target_descriptions = &color;
    pipelineInfo.target_info.num_color_targets = 1;
    auto* normal = SDL_CreateGPUGraphicsPipeline(device, &pipelineInfo);
    pipelineInfo.rasterizer_state.front_face = SDL_GPU_FRONTFACE_CLOCKWISE;
    auto* mirrored = SDL_CreateGPUGraphicsPipeline(device, &pipelineInfo);
    require(normal && mirrored, "create pipelines");
    const std::array vertices = {Vertex{{-0.75F, 0.5F, 0.5F}}, Vertex{{-0.75F, 0, 0.5F}},
                                 Vertex{{-0.25F, 0, 0.5F}},    Vertex{{-0.75F, 0.5F, 0.5F}},
                                 Vertex{{-0.25F, 0, 0.5F}},    Vertex{{-0.25F, 0.5F, 0.5F}}};
    const SDL_GPUBufferCreateInfo bufferInfo{SDL_GPU_BUFFERUSAGE_VERTEX, sizeof(vertices), 0};
    auto* buffer = SDL_CreateGPUBuffer(device, &bufferInfo);
    const SDL_GPUTransferBufferCreateInfo uploadInfo{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
                                                     sizeof(vertices), 0};
    const SDL_GPUTransferBufferCreateInfo downloadInfo{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD,
                                                       64 * 64 * 4, 0};
    auto* upload = SDL_CreateGPUTransferBuffer(device, &uploadInfo);
    auto* download = SDL_CreateGPUTransferBuffer(device, &downloadInfo);
    require(buffer && upload && download, "create buffers");
    auto* mapping = SDL_MapGPUTransferBuffer(device, upload, false);
    require(mapping != nullptr, "map vertices");
    std::memcpy(mapping, vertices.data(), sizeof(vertices));
    SDL_UnmapGPUTransferBuffer(device, upload);
    SDL_GPUTextureCreateInfo textureInfo{};
    textureInfo.type = SDL_GPU_TEXTURETYPE_2D;
    textureInfo.format = color.format;
    textureInfo.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    textureInfo.width = textureInfo.height = 64;
    textureInfo.layer_count_or_depth = textureInfo.num_levels = 1;
    auto* target = SDL_CreateGPUTexture(device, &textureInfo);
    require(target != nullptr, "create target");
    bool allExact = true;
    for (int pose = 0; pose < 3; ++pose) {
        for (int mirror = 0; mirror < 2; ++mirror) {
            auto* command = SDL_AcquireGPUCommandBuffer(device);
            require(command != nullptr, "acquire command");
            auto* copy = SDL_BeginGPUCopyPass(command);
            require(copy != nullptr, "begin upload");
            const SDL_GPUTransferBufferLocation source{upload, 0};
            const SDL_GPUBufferRegion destination{buffer, 0, sizeof(vertices)};
            SDL_UploadToGPUBuffer(copy, &source, &destination, false);
            SDL_EndGPUCopyPass(copy);
            SDL_GPUColorTargetInfo targetInfo{};
            targetInfo.texture = target;
            targetInfo.clear_color = {0, 0, 0, 1};
            targetInfo.load_op = SDL_GPU_LOADOP_CLEAR;
            targetInfo.store_op = SDL_GPU_STOREOP_STORE;
            auto* pass = SDL_BeginGPURenderPass(command, &targetInfo, 1, nullptr);
            require(pass != nullptr, "begin render");
            SDL_BindGPUGraphicsPipeline(pass, mirror ? mirrored : normal);
            const SDL_GPUBufferBinding vertexBinding{buffer, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &vertexBinding, 1);
            const auto frame = identity();
            SDL_PushGPUVertexUniformData(command, 0, frame.data(), sizeof(frame));
            std::array<Matrix, 64> palette;
            palette.fill(identity());
            const float time = static_cast<float>(pose) * 0.5F;
            palette[1][12] = 0.25F * time;
            palette[2][12] = 0.5F * time;
            palette[63][12] = 1.25F * time;
            SDL_PushGPUVertexUniformData(command, 2, palette.data(), sizeof(palette));
            for (int draw = 0; draw < 2; ++draw) {
                DrawData data{identity(), draw == 0 ? std::array{1.F, 0.F, 0.F, 1.F}
                                                    : std::array{0.F, 1.F, 0.F, 1.F}};
                data.world[0] = mirror ? -1.F : 1.F;
                data.world[13] = draw == 0 ? 0.F : -0.75F;
                SDL_PushGPUVertexUniformData(command, 1, &data, sizeof(data));
                SDL_DrawGPUPrimitives(pass, 6, 1, 0, 0);
            }
            SDL_EndGPURenderPass(pass);
            copy = SDL_BeginGPUCopyPass(command);
            require(copy != nullptr, "begin download");
            const SDL_GPUTextureRegion region{target, 0, 0, 0, 0, 0, 64, 64, 1};
            const SDL_GPUTextureTransferInfo transfer{download, 0, 64, 64};
            SDL_DownloadFromGPUTexture(copy, &region, &transfer);
            SDL_EndGPUCopyPass(copy);
            auto* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
            require(fence && SDL_WaitForGPUFences(device, true, &fence, 1), "wait readback");
            SDL_ReleaseGPUFence(device, fence);
            const auto* pixels = static_cast<const unsigned char*>(
                SDL_MapGPUTransferBuffer(device, download, false));
            require(pixels != nullptr, "map image");
            const auto name = "pose-" + std::to_string(pose) + (mirror ? "-mirror" : "-normal");
            std::ofstream image(output / (name + ".rgba"), std::ios::binary);
            image.write(reinterpret_cast<const char*>(pixels), 64 * 64 * 4);
            require(image.good(), "write image");
            int different = 0;
            const int left = mirror ? 40 - 8 * pose : 8 + 8 * pose;
            for (int y = 0; y < 64; ++y) {
                for (int x = 0; x < 64; ++x) {
                    const bool inside = x >= left && x < left + 16;
                    const std::array<unsigned char, 4> expected = {
                        static_cast<unsigned char>(inside && y >= 16 && y < 32 ? 255 : 0),
                        static_cast<unsigned char>(inside && y >= 40 && y < 56 ? 255 : 0), 0, 255};
                    if (std::memcmp(pixels + (y * 64 + x) * 4, expected.data(), 4) != 0) {
                        ++different;
                    }
                }
            }
            SDL_UnmapGPUTransferBuffer(device, download);
            report["images"].push_back({{"name", name}, {"different_pixels", different}});
            allExact = allExact && different == 0;
        }
    }
    SDL_ReleaseGPUTexture(device, target);
    SDL_ReleaseGPUTransferBuffer(device, download);
    SDL_ReleaseGPUTransferBuffer(device, upload);
    SDL_ReleaseGPUBuffer(device, buffer);
    SDL_ReleaseGPUGraphicsPipeline(device, normal);
    SDL_ReleaseGPUGraphicsPipeline(device, mirrored);
    SDL_ReleaseGPUShader(device, vertex);
    SDL_ReleaseGPUShader(device, fragment);
    SDL_DestroyGPUDevice(device);
    SDL_Quit();
    report["status"] = allExact ? "validated" : "failed";
    std::ofstream result(output / "result.json");
    result << report.dump(2) << '\n';
    require(result.good(), "write result");
    std::puts(report.dump(2).c_str());
    return allExact ? 0 : 1;
}
