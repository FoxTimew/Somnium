// Drives bounded simulation and VSYNC presentation on the window thread.
// An initialized game's stop hook runs on both successful and failed exits.
#include "play_session.hpp"
#include "scene_audio.hpp"
#include "scene_rendering.hpp"
#include "ui_rendering.hpp"
#if defined(SOMNIUM_ENABLE_ITERATION)
#include "edit_session.hpp"
#include "shader_reload.hpp"
#include <somnium/runtime/reloadable_game.hpp>
#endif
#include <somnium/runtime/engine.hpp>

#include <somnium/core/assert.hpp>
#include <somnium/core/clock.hpp>
#include <somnium/core/conventions.hpp>
#include <somnium/core/log.hpp>
#include <somnium/core/profile.hpp>
#include <somnium/gpu/device.hpp>
#include <somnium/platform/file_reader.hpp>
#include <somnium/platform/platform.hpp>
#include <somnium/runtime/fixed_step.hpp>
#include <somnium/scene/animation.hpp>
#include <somnium/scene/audio.hpp>
#if defined(SOMNIUM_ENABLE_DEBUG_UI)
#include <somnium/debug_ui/overlay.hpp>
#endif

#include <array>
#include <utility>

namespace somnium::runtime {
struct Engine::Impl {
    std::unique_ptr<platform::Platform> platform;
    platform::FileReader resources;
    std::unique_ptr<gpu::Device> gpu;
    std::unique_ptr<renderer::Renderer> renderer;
    std::unique_ptr<renderer::UiRenderer> uiRenderer;
    assets::ModelLoader loader;
    assets::AssetManager<assets::Model> models;
    assets::SoundLoader soundLoader;
    audio::SoundManager sounds;
    assets::FontLoader fontLoader;
    assets::ImageLoader imageLoader;
    assets::AssetManager<assets::Font> fonts;
    assets::AssetManager<assets::Image> images;
    std::unique_ptr<audio::Device> audio;
    std::unique_ptr<SceneAudio> sceneAudio;
    scene::AssetContext assets{models, &sounds, &fonts, &images};
    std::unique_ptr<scene::World> world;
    std::unique_ptr<SceneRendering> scene;
    std::unique_ptr<UiRendering> ui;
    core::QuadList interface;
    std::string scenePath, inputPath;
    gpu::Texture depth{};
    gpu::Texture linearColor{};
    gpu::Texture captureTarget{};
    gpu::ColorFormat presentationFormat{};
    Impl(std::unique_ptr<platform::Platform> window, platform::FileReader reader,
         std::unique_ptr<gpu::Device> device, std::unique_ptr<renderer::Renderer> rendering)
        : platform(std::move(window)), resources(std::move(reader)), gpu(std::move(device)),
          renderer(std::move(rendering)), models(resources, loader), sounds(resources, soundLoader),
          fonts(resources, fontLoader), images(resources, imageLoader) {
        interface.quads.reserve(core::kMaxUiQuads);
    }
    ~Impl() {
        if (captureTarget)
            (void)gpu->destroy(captureTarget);
        if (depth)
            (void)gpu->destroy(depth);
        if (linearColor)
            (void)gpu->destroy(linearColor);
    }
#if defined(SOMNIUM_ENABLE_DEBUG_UI)
    std::unique_ptr<debug_ui::Overlay> overlay = nullptr;
#endif
    bool hasRun = false;
#if defined(SOMNIUM_ENABLE_ITERATION)
    std::optional<platform::SourceFiles> sourceFiles;
    std::string editorReplayPath;
    ReloadableGame* module = nullptr;
#endif
};

Engine::Engine(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {
    SOMNIUM_PROFILE_ALLOC(this, sizeof(Engine));
}
Engine::~Engine() {
    SOMNIUM_PROFILE_FREE(this);
}

Result<std::unique_ptr<Engine>> Engine::create(const EngineConfig& config) {
    if (config.scenePath.empty())
        return tl::unexpected(Error{ErrorCode::InvalidArgument, "Scene path is required"});
    auto platform = platform::Platform::create({config.title, config.width, config.height});
    if (!platform) {
        return tl::unexpected(platform.error());
    }
#if defined(SOMNIUM_ENABLE_ITERATION)
    if (!config.resourceRoot.empty())
        return tl::unexpected(
            Error{ErrorCode::InvalidArgument, "Iteration uses sourceRoot instead of resourceRoot"});
    auto sourceFiles = platform::SourceFiles::create(config.sourceRoot);
    if (!sourceFiles)
        return tl::unexpected(sourceFiles.error());
    auto resources = sourceFiles->dataReader(config.dataRoots);
#else
    if (!config.resourceRoot.empty() && !config.dataRoots.empty())
        return tl::unexpected(Error{ErrorCode::InvalidArgument,
                                    "A single resource root cannot have source fallbacks"});
    auto resources = config.resourceRoot.empty()
                         ? platform::FileReader::createDefault(config.dataRoots)
                         : platform::FileReader::create(config.resourceRoot);
#endif
    if (!resources) {
        return tl::unexpected(resources.error());
    }
    auto name = config.backend;
    if (name.empty()) {
#if defined(_WIN32)
        name = "direct3d12";
#elif defined(__APPLE__)
        name = "metal";
#else
        name = "vulkan";
#endif
    }
    gpu::Backend backend;
    if (name == "vulkan")
        backend = gpu::Backend::Vulkan;
    else if (name == "direct3d12")
        backend = gpu::Backend::D3D12;
    else if (name == "metal")
        backend = gpu::Backend::Metal;
    else
        return tl::unexpected(Error{ErrorCode::InvalidArgument, "Unknown graphics backend"});
    auto device = gpu::Device::create({backend, SOMNIUM_GPU_DEBUG != 0});
    if (!device)
        return tl::unexpected(device.error());
    auto format = (*device)->attachWindow(**platform, gpu::Composition::SdrLinear);
    if (!format)
        return tl::unexpected(format.error());
    auto renderer = renderer::Renderer::create(**device, *resources, gpu::ColorFormat::Rgba16Float);
    if (!renderer)
        return tl::unexpected(renderer.error());
    Log::write("gpu", Log::Level::Info, (*device)->info().driver + ": " + (*device)->info().name);
    auto impl = std::make_unique<Impl>(std::move(*platform), std::move(*resources),
                                       std::move(*device), std::move(*renderer));
    auto interfaceRenderer = renderer::UiRenderer::create(*impl->gpu, impl->resources);
    if (!interfaceRenderer)
        return tl::unexpected(interfaceRenderer.error());
    impl->uiRenderer = std::move(*interfaceRenderer);
    auto interfaceResources = UiRendering::create(*impl->gpu, impl->fonts, impl->images);
    if (!interfaceResources)
        return tl::unexpected(interfaceResources.error());
    impl->ui = std::move(*interfaceResources);
    auto audio = audio::Device::create(impl->sounds, {config.gain, config.muted});
    if (!audio)
        return tl::unexpected(audio.error());
    impl->audio = std::move(*audio);
    impl->sceneAudio = std::make_unique<SceneAudio>(*impl->audio, impl->sounds);
    Log::write("audio", Log::Level::Info, "{}: {} ({} Hz, {} channels, {} frames)",
               impl->audio->info().driver, impl->audio->info().name, impl->audio->info().sampleRate,
               impl->audio->info().channels, impl->audio->info().bufferFrames);
    impl->scenePath = config.scenePath;
    impl->presentationFormat = *format;
    impl->inputPath = config.inputPath;
#if defined(SOMNIUM_ENABLE_ITERATION)
    impl->sourceFiles = std::move(*sourceFiles);
    impl->editorReplayPath = config.editorReplayPath;
#endif
    if (!config.replayPath.empty()) {
        auto replay = platform::InputReplay::load(impl->resources, config.replayPath);
        if (!replay)
            return tl::unexpected(replay.error());
        impl->platform->setReplay(std::move(*replay));
    }
#if defined(SOMNIUM_ENABLE_ITERATION)
    else if (!config.editorReplayPath.empty()) {
        auto replay = platform::InputReplay::parse(R"({"version":1,"events":[]})");
        if (!replay)
            return tl::unexpected(replay.error());
        impl->platform->setReplay(std::move(*replay));
    }
#endif
#if defined(SOMNIUM_ENABLE_DEBUG_UI)
    auto overlay = debug_ui::Overlay::create(*impl->platform, *impl->gpu);
    if (!overlay)
        return tl::unexpected(overlay.error());
    impl->overlay = std::move(*overlay);
#endif
    return std::unique_ptr<Engine>(new Engine(std::move(impl)));
}

#if defined(SOMNIUM_ENABLE_ITERATION)
Result<RunStats> Engine::run(ReloadableGame& game, RunOptions options) {
    m_impl->module = &game;
    return run(game, game.codecs(), options);
}
#endif
Result<RunStats> Engine::run(Gameplay& game, const scene::CodecRegistry& codecs,
                             RunOptions options) {
    if (m_impl->hasRun) {
        return tl::unexpected(Error{ErrorCode::InvalidState, "An engine session runs only once"});
    }
    m_impl->hasRun = true;
    if (options.captureFrame && options.captureSteps == 0)
        return tl::unexpected(
            Error{ErrorCode::InvalidArgument, "Frame capture requires a replay tick"});
    auto loaded = scene::load(m_impl->resources, m_impl->scenePath, codecs, &m_impl->assets);
    if (!loaded)
        return tl::unexpected(loaded.error());
    m_impl->world = std::move(*loaded);
    struct StopAudio {
        SceneAudio& audio;
        ~StopAudio() {
            const auto stopped = audio.stop();
            SOMNIUM_VERIFY(stopped);
        }
    } stopAudio{*m_impl->sceneAudio};
    auto mapping = input::Configuration::load(m_impl->resources, m_impl->inputPath);
    if (!mapping)
        return tl::unexpected(mapping.error());
    input::Input input(std::move(*mapping));
    if (options.captureSteps != 0 && !m_impl->platform->replaying())
        return tl::unexpected(
            Error{ErrorCode::InvalidArgument, "Capture requires an input replay"});
#if defined(SOMNIUM_ENABLE_ITERATION)
    IterationSession session(m_impl->world, game, codecs, input.configuration(), &m_impl->assets,
                             m_impl->sceneAudio.get());
    EditSession editor(m_impl->world, session, codecs, *m_impl->sourceFiles, m_impl->scenePath,
                       &m_impl->assets);
    std::unique_ptr<ShaderReload> shaderReload;
    std::unique_ptr<ShaderReload> uiShaderReload;
    std::string sceneShaderDiagnostic, uiShaderDiagnostic;
    std::string moduleDiagnostic;
    double watchSeconds = 0;
    if (options.watchShaders) {
        shaderReload = std::make_unique<ShaderReload>(m_impl->resources, *m_impl->renderer);
        uiShaderReload = std::make_unique<ShaderReload>(m_impl->resources, *m_impl->uiRenderer);
    }
    auto baseline = editor.initialize();
    if (!baseline)
        return tl::unexpected(baseline.error());
    m_impl->overlay->configureEditor(codecs);
    if (m_impl->module)
        m_impl->overlay->moduleDiagnostic(
            {}, {m_impl->module->imageCount(), m_impl->module->retainedBytes()});
    std::vector<EditorReplayEntry> editorReplay;
    std::size_t editorCursor = 0;
    if (!m_impl->editorReplayPath.empty()) {
        auto bytes = m_impl->resources.read(m_impl->editorReplayPath);
        if (!bytes)
            return tl::unexpected(bytes.error());
        auto replay = parseEditorReplay(
            std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()));
        if (!replay)
            return tl::unexpected(replay.error());
        editorReplay = std::move(*replay);
    }
    scene::Json report;
    if (options.iterationReport) {
        auto initial = scene::serialize(*m_impl->world, codecs);
        if (!initial)
            return tl::unexpected(initial.error());
        report = {
            {"version", 1}, {"initial", std::move(*initial)}, {"events", scene::Json::array()}};
    }
    if (!options.startEditing) {
        auto started = session.play(0);
        if (!started)
            return tl::unexpected(started.error());
    }
    auto toolMapping = debug_ui::Overlay::iterationMapping();
    if (!toolMapping)
        return tl::unexpected(toolMapping.error());
    std::unique_ptr<input::Input> toolInput;
    if (options.startEditing)
        toolInput = std::make_unique<input::Input>(*toolMapping);
    auto initialized = m_impl->overlay->initializeToolCamera(*m_impl->world, *toolMapping);
    if (!initialized)
        return tl::unexpected(initialized.error());
#else
    auto started = game.start(*m_impl->world, {input.configuration(), 0, m_impl->sceneAudio.get()});
    if (!started)
        return tl::unexpected(started.error());
    struct StopGame {
        Gameplay& game;
        std::unique_ptr<scene::World>& world;
        ~StopGame() {
            game.stop(*world);
        }
    } stopGame{game, m_impl->world};
#endif
    auto propagated = m_impl->world->propagate();
    if (!propagated)
        return tl::unexpected(propagated.error());
    auto enqueue = [&](std::span<const core::InputEvent> events) -> Result<void> {
        auto queued = input.enqueue(events);
        if (!queued)
            return queued;
#if defined(SOMNIUM_ENABLE_ITERATION)
        if (toolInput)
            return toolInput->enqueue(events);
#endif
        return {};
    };
    m_impl->scene = std::make_unique<SceneRendering>(*m_impl->renderer, m_impl->models);
    auto resources = m_impl->scene->prepare(*m_impl->world);
    if (!resources)
        return tl::unexpected(resources.error());
    std::unique_ptr<SceneRendering> preparedScene;
    std::unique_ptr<UiRendering> preparedUi;
    PlaySession play(m_impl->world, game, codecs, input, &m_impl->assets, m_impl->sceneAudio.get(),
                     m_impl->sceneAudio.get(),
                     {[&](const scene::World& candidate) -> Result<void> {
                          preparedScene =
                              std::make_unique<SceneRendering>(*m_impl->renderer, m_impl->models);
                          auto prepared = preparedScene->prepare(candidate);
                          if (!prepared)
                              return prepared;
                          auto ui =
                              UiRendering::create(*m_impl->gpu, m_impl->fonts, m_impl->images);
                          if (!ui)
                              return tl::unexpected(ui.error());
                          preparedUi = std::move(*ui);
                          return preparedUi->prepare(candidate);
                      },
                      [&] {
                          m_impl->scene = std::move(preparedScene);
                          m_impl->ui = std::move(preparedUi);
                      },
                      [&] {
                          preparedScene.reset();
                          preparedUi.reset();
                      }});
    bool playing = true;
#if defined(SOMNIUM_ENABLE_ITERATION)
    playing = session.playing();
#endif
    if (playing) {
        auto reset = play.reset(0);
        if (!reset)
            return tl::unexpected(reset.error());
        auto audioStarted = m_impl->sceneAudio->start(*m_impl->world, play.paused());
        if (!audioStarted)
            return tl::unexpected(audioStarted.error());
    }
    core::Clock clock;
    FixedStep accumulator;
    RunStats stats;
    double captureSeconds = 0;
    bool captureReady = false;
    std::uint32_t frozenFrames = 0;
    gpu::FrameSize previousSize;
    core::Extent2D inputExtent{core::kUiReferenceWidth, core::kUiReferenceHeight};
    bool interfaceDirty = true;
    bool firstModelFrame = true;
    // Events collected after acquisition wait for the next UI capture decision.
    std::pmr::vector<core::InputEvent> deferredInput;
    deferredInput.reserve(128);
    for (;;) {
        SOMNIUM_PROFILE_SCOPE("runtime.frame");
        const auto events = m_impl->platform->pollEvents(stats.fixedSteps);
        if (events.quitRequested) {
            break;
        }
        if (events.clockResetRequested) {
            clock.reset();
            accumulator.reset();
        }
        const auto frameSeconds = clock.sampleSeconds();
        auto pixelExtent = m_impl->platform->pixelExtent();
        if (!pixelExtent)
            return tl::unexpected(pixelExtent.error());
        // A minimized window may report zero; keep the last drawable hit-test extent.
        if (pixelExtent->width && pixelExtent->height)
            inputExtent = *pixelExtent;
#if defined(SOMNIUM_ENABLE_ITERATION)
        if (shaderReload || options.watchGameplay)
            watchSeconds += frameSeconds;
#endif
#if defined(SOMNIUM_ENABLE_DEBUG_UI)
        const auto settings = m_impl->audio->settings();
        const auto audioStats = m_impl->audio->statistics();
        m_impl->overlay->audioState(
            {settings.gain, settings.muted, audioStats.active, audioStats.underruns});
#if defined(SOMNIUM_ENABLE_ITERATION)
        m_impl->overlay->iterationState(session.playing(), editor.dirty(), editor.revision(),
                                        editor.error());
        m_impl->overlay->historyState(
            {editor.undoCount(), editor.redoCount(), editor.historyBytes()});
#endif
        const auto captureInput =
            m_impl->overlay->update(frameSeconds, *m_impl->world, input.configuration(),
                                    input.state(), m_impl->platform->replaying());
        input.setCapture(captureInput);
        if (auto requested = m_impl->overlay->takeAudioSettings()) {
            auto applied = m_impl->audio->setSettings({requested->gain, requested->muted});
            if (!applied)
                return tl::unexpected(applied.error());
        }
#if defined(SOMNIUM_ENABLE_ITERATION)
        if (toolInput)
            toolInput->setCapture(captureInput);
#endif
#endif
        auto queued = enqueue(deferredInput);
        if (!queued)
            return tl::unexpected(queued.error());
        deferredInput.clear();
        queued = enqueue(events.input);
        if (!queued)
            return tl::unexpected(queued.error());
        auto batch = accumulator.advance(frameSeconds);
        if (!batch) {
            return tl::unexpected(batch.error());
        }
        for (std::uint32_t step = 0; step < batch->steps; ++step) {
            if (options.captureSteps != 0 && stats.fixedSteps >= options.captureSteps)
                break;
            SOMNIUM_PROFILE_SCOPE("runtime.fixed_update");
#if defined(SOMNIUM_ENABLE_ITERATION)
            if (shaderReload) {
                shaderReload->poll(watchSeconds);
                uiShaderReload->poll(watchSeconds);
                if (sceneShaderDiagnostic != shaderReload->diagnostic() ||
                    uiShaderDiagnostic != uiShaderReload->diagnostic()) {
                    sceneShaderDiagnostic = shaderReload->diagnostic();
                    uiShaderDiagnostic = uiShaderReload->diagnostic();
                    auto diagnostic = sceneShaderDiagnostic;
                    if (!uiShaderDiagnostic.empty()) {
                        if (!diagnostic.empty())
                            diagnostic += '\n';
                        diagnostic += uiShaderDiagnostic;
                    }
                    m_impl->overlay->shaderDiagnostic(diagnostic);
                }
            }
            if (options.watchGameplay && m_impl->module) {
                auto& module = *m_impl->module;
                auto changed = module.changed(watchSeconds);
                if (!changed) {
                    moduleDiagnostic = changed.error().message;
                    Log::write("iteration", Log::Level::Warning, moduleDiagnostic);
                } else if (*changed) {
                    auto prefilling = m_impl->sceneAudio->prefill(*m_impl->world,
                                                                  core::kAudioModulePrefillFrames);
                    if (!prefilling)
                        return tl::unexpected(prefilling.error());
                    std::vector<const scene::WorldSnapshot*> preserved;
                    preserved.reserve(editor.history().size() + 1);
                    for (const auto& snapshot : editor.history())
                        preserved.push_back(&snapshot);
                    if (session.playing())
                        preserved.push_back(&session.editingSnapshot());
                    auto replaced = module.replace(
                        m_impl->world,
                        {input.configuration(), play.simulationTick(), m_impl->sceneAudio.get()},
                        session.playing(), &m_impl->assets, preserved, {}, play.initial());
                    if (!module.usable()) {
                        session.abandon();
                        return tl::unexpected(replaced.error());
                    }
                    editor.exchangedWorld();
                    if (session.playing() && replaced) {
                        auto projected = play.reproject();
                        if (!projected)
                            return tl::unexpected(projected.error());
                    }
                    auto preparedAudio = m_impl->sceneAudio->prepare(*m_impl->world);
                    if (!preparedAudio)
                        return tl::unexpected(preparedAudio.error());
                    auto syncedAudio = m_impl->sceneAudio->synchronize(*m_impl->world);
                    if (!syncedAudio)
                        return tl::unexpected(syncedAudio.error());
                    moduleDiagnostic = replaced ? std::string{} : replaced.error().message;
                    if (!replaced)
                        Log::write("iteration", Log::Level::Warning, moduleDiagnostic);
                    else
                        Log::write("iteration", Log::Level::Info, "Gameplay reloaded at tick {}",
                                   stats.fixedSteps);
                }
                m_impl->overlay->moduleDiagnostic(moduleDiagnostic,
                                                  {module.imageCount(), module.retainedBytes()});
            }
#endif
            auto replay = m_impl->platform->replayEvents(stats.fixedSteps);
            if (!replay)
                return tl::unexpected(replay.error());
            queued = enqueue(*replay);
            if (!queued)
                return tl::unexpected(queued.error());
            auto state = input.advance(stats.fixedSteps);
            if (!state)
                return tl::unexpected(state.error());
#if defined(SOMNIUM_ENABLE_ITERATION)
            bool beganPlay = false;
            const auto command = [&](const scene::Json& value) -> Result<EditEffect> {
                const bool wasPlaying = session.playing();
                const auto operation = scene::readString(value, "op");
                if (wasPlaying && operation && *operation == "stop" &&
                    scene::requireFields(value, {"op"})) {
                    auto prefilling =
                        m_impl->sceneAudio->prefill(*m_impl->world, core::kAudioScenePrefillFrames);
                    if (!prefilling)
                        return tl::unexpected(prefilling.error());
                }
                auto effect = editor.execute(value, stats.fixedSteps);
                if (!effect)
                    Log::write("iteration", Log::Level::Warning, effect.error().message);
                else {
                    if (effect->selected) {
                        m_impl->overlay->selectEntity(*effect->selected);
                        m_impl->overlay->selectComponent(effect->component);
                    }
                    if (wasPlaying != session.playing()) {
                        playing = session.playing();
                        if (playing) {
                            beganPlay = true;
                            toolInput.reset();
                            auto reset = play.reset(stats.fixedSteps);
                            if (!reset)
                                return tl::unexpected(reset.error());
                            auto prepared = m_impl->scene->prepare(*m_impl->world);
                            if (!prepared)
                                return tl::unexpected(prepared.error());
                            auto started = m_impl->sceneAudio->start(*m_impl->world, play.paused());
                            if (!started)
                                return tl::unexpected(started.error());
                        } else {
                            auto stopped = m_impl->sceneAudio->stop();
                            if (!stopped)
                                return tl::unexpected(stopped.error());
                            toolInput = std::make_unique<input::Input>(
                                *toolMapping, std::pmr::get_default_resource(), stats.fixedSteps);
                        }
                    }
                }
                return effect;
            };
            for (const auto& text : m_impl->overlay->takeCommands())
                (void)command(scene::Json::parse(text, nullptr, false));
            while (editorCursor < editorReplay.size() &&
                   editorReplay[editorCursor].step <= stats.fixedSteps) {
                const auto& entry = editorReplay[editorCursor++];
                if (entry.step != stats.fixedSteps)
                    return tl::unexpected(
                        Error{ErrorCode::InvalidState, "Editor replay step was missed"});
                auto effect = command(entry.command);
                const bool expected =
                    entry.errorContains.empty()
                        ? bool(effect)
                        : !effect &&
                              effect.error().message.find(entry.errorContains) != std::string::npos;
                if (!expected)
                    return tl::unexpected(Error{
                        ErrorCode::InvalidState,
                        "Editor replay expectation failed: " +
                            (effect ? std::string("unexpected success") : effect.error().message)});
                if (options.iterationReport) {
                    auto canonical = scene::serialize(*m_impl->world, codecs);
                    if (!canonical)
                        return tl::unexpected(canonical.error());
                    report["events"].push_back({{"step", entry.step},
                                                {"command", entry.command},
                                                {"accepted", bool(effect)},
                                                {"error", effect ? "" : effect.error().message},
                                                {"playing", session.playing()},
                                                {"dirty", editor.dirty()},
                                                {"canonical", std::move(*canonical)}});
                }
            }
            if (session.playing() && !beganPlay) {
#endif
                auto updated = play.step({core::kFixedStepSeconds, stats.fixedSteps, *state,
                                          m_impl->sceneAudio.get(), inputExtent});
                if (!updated)
                    return tl::unexpected(updated.error());
#if defined(SOMNIUM_ENABLE_ITERATION)
            } else if (!session.playing()) {
                auto toolState = toolInput->advance(stats.fixedSteps);
                if (!toolState)
                    return tl::unexpected(toolState.error());
                m_impl->overlay->updateToolCamera(*toolState, core::kFixedStepSeconds);
            }
#endif
            propagated = m_impl->world->propagate();
            if (!propagated)
                return tl::unexpected(propagated.error());
            ++stats.fixedSteps;
            interfaceDirty = true;
            if (playing && play.quits())
                break;
        }
        const bool frozen = options.captureSteps != 0 && stats.fixedSteps >= options.captureSteps;
        if (frozen) {
            auto paused = m_impl->audio->setPaused(true);
            if (!paused)
                return tl::unexpected(paused.error());
        }
        auto filledAudio = m_impl->sceneAudio->refill(*m_impl->world);
        if (!filledAudio)
            return tl::unexpected(filledAudio.error());
        if (captureReady)
            captureSeconds += frameSeconds;
        resources = m_impl->scene->prepare(*m_impl->world);
        if (!resources)
            return tl::unexpected(resources.error());
        resources = m_impl->ui->prepare(*m_impl->world);
        if (!resources)
            return tl::unexpected(resources.error());
        auto begun = m_impl->gpu->beginFrame();
        if (!begun)
            return tl::unexpected(begun.error());
        struct FinishFrame {
            gpu::Device& device;
            bool active = true;
            ~FinishFrame() {
                if (active) {
                    const auto finished = device.finishFrame();
                    SOMNIUM_VERIFY(finished);
                }
            }
        } frame{*m_impl->gpu};
        auto size = m_impl->gpu->acquireSwapchain();
        if (!size)
            return tl::unexpected(size.error());
        // A bounded sandbox run exercises closing after acquisition, before a render pass.
        if ((playing && play.quits()) ||
            (options.frameLimit != 0 && stats.frames >= options.frameLimit) ||
            stats.capture.has_value() || captureSeconds >= 3.0) {
            auto quit = m_impl->platform->requestQuit();
            if (!quit)
                return tl::unexpected(quit.error());
        }
        const auto afterAcquire = m_impl->platform->pollEvents(stats.fixedSteps);
        if (afterAcquire.input.size() > deferredInput.capacity())
            Log::write("runtime", Log::Level::Warning,
                       "Input burst grows deferred frame storage: {} events",
                       afterAcquire.input.size());
        deferredInput.assign(afterAcquire.input.begin(), afterAcquire.input.end());
        if (afterAcquire.quitRequested) {
            frame.active = false;
            auto submitted = m_impl->gpu->submitFrame();
            if (!submitted)
                return tl::unexpected(submitted.error());
            Log::write("runtime", Log::Level::Info,
                       "Close during frame: acquired command buffer submitted");
            break;
        }
        if (afterAcquire.clockResetRequested) {
            clock.reset();
            accumulator.reset();
        }
        if (!size->drawable()) {
            auto paused = m_impl->audio->setPaused(true);
            if (!paused)
                return tl::unexpected(paused.error());
            frame.active = false;
            auto submitted = m_impl->gpu->submitFrame();
            if (!submitted)
                return tl::unexpected(submitted.error());
            Log::write("runtime", Log::Level::Info, "Swapchain unavailable: waiting for events");
            // Do not wait indefinitely after consuming a restore event above.
            if (!afterAcquire.clockResetRequested) {
                auto waited = m_impl->platform->waitEvents();
                if (!waited)
                    return tl::unexpected(waited.error());
            }
            clock.reset();
            accumulator.reset();
            continue;
        }
        if (playing && !frozen && m_impl->audio->paused()) {
            auto resumed = m_impl->audio->setPaused(false);
            if (!resumed)
                return tl::unexpected(resumed.error());
        }
        if (size->width != previousSize.width || size->height != previousSize.height) {
            Log::write("runtime", Log::Level::Info,
                       "Swapchain extent " + std::to_string(size->width) + "x" +
                           std::to_string(size->height));
            auto color =
                m_impl->gpu->createTexture({gpu::TextureKind::ColorRgba16Float, size->width,
                                            size->height, m_impl->world->settings.clearColor});
            if (!color)
                return tl::unexpected(color.error());
            auto depth =
                m_impl->gpu->createTexture({gpu::TextureKind::Depth32, size->width, size->height});
            if (!depth) {
                (void)m_impl->gpu->destroy(*color);
                return tl::unexpected(depth.error());
            }
            if (m_impl->depth) {
                auto retired = m_impl->gpu->destroy(m_impl->depth);
                if (!retired) {
                    (void)m_impl->gpu->destroy(*depth);
                    (void)m_impl->gpu->destroy(*color);
                    return tl::unexpected(retired.error());
                }
            }
            m_impl->depth = *depth;
            if (m_impl->linearColor) {
                auto retired = m_impl->gpu->destroy(m_impl->linearColor);
                if (!retired) {
                    (void)m_impl->gpu->destroy(*color);
                    return tl::unexpected(retired.error());
                }
            }
            m_impl->linearColor = *color;
            previousSize = *size;
            interfaceDirty = true;
        }
        if (interfaceDirty) {
            m_impl->interface.extent = {size->width, size->height};
            m_impl->interface.quads.clear();
            ui::Context context(m_impl->interface, *m_impl->ui);
            auto emitted = game.emitInterface(*m_impl->world, context);
            if (!emitted)
                return tl::unexpected(emitted.error());
            interfaceDirty = false;
        }
        const SceneView* view = nullptr;
#if defined(SOMNIUM_ENABLE_ITERATION)
        std::optional<SceneView> toolView;
        if (!session.playing()) {
            toolView.emplace(m_impl->overlay->toolPose(), m_impl->overlay->toolLens());
            view = &*toolView;
        }
#endif
        const auto interpolation =
            frozen || view || (playing && play.paused()) ? 1.F : static_cast<float>(batch->alpha);
        auto extracted = m_impl->scene->extract(*m_impl->world, interpolation, *size, view);
        if (!extracted)
            return tl::unexpected(extracted.error());
        const auto& sceneFrame = m_impl->scene->frame();
        // Frozen frames prime the UI from the exact requested fixed-step state.
        // Iteration also lets a selection's deferred hierarchy scroll take effect.
        const bool capture = options.captureFrame && captureReady;
        if (capture) {
            gpu::TextureKind kind{};
            switch (m_impl->presentationFormat) {
            case gpu::ColorFormat::Rgba8:
                kind = gpu::TextureKind::ColorRgba8;
                break;
            case gpu::ColorFormat::Bgra8:
                kind = gpu::TextureKind::ColorBgra8;
                break;
            case gpu::ColorFormat::Rgba8Srgb:
                kind = gpu::TextureKind::ColorRgba8Srgb;
                break;
            case gpu::ColorFormat::Bgra8Srgb:
                kind = gpu::TextureKind::ColorBgra8Srgb;
                break;
            case gpu::ColorFormat::Rgba16Float:
                return tl::unexpected(Error{ErrorCode::Gpu, "Unexpected HDR swapchain"});
            }
            auto target = m_impl->gpu->createTexture(
                {kind, size->width, size->height, sceneFrame.clearColor});
            if (!target)
                return tl::unexpected(target.error());
            m_impl->captureTarget = *target;
            auto selected = m_impl->gpu->setPresentationTarget(*target);
            if (!selected)
                return tl::unexpected(selected.error());
        }
#if defined(SOMNIUM_ENABLE_DEBUG_UI)
        auto prepared = m_impl->overlay->prepare();
        if (!prepared)
            return tl::unexpected(prepared.error());
#endif
        auto rendered =
            m_impl->renderer->record({m_impl->linearColor, m_impl->depth, sceneFrame.clearColor},
                                     sceneFrame.uniforms, sceneFrame.draws);
        if (!rendered)
            return tl::unexpected(rendered.error());
        rendered = m_impl->uiRenderer->record({m_impl->linearColor, {}, {}, 1, true},
                                              m_impl->interface, m_impl->ui->bindings());
        if (!rendered)
            return tl::unexpected(rendered.error());
        rendered = m_impl->gpu->resolveColor({.linear = m_impl->linearColor});
        if (!rendered)
            return tl::unexpected(rendered.error());
#if defined(SOMNIUM_ENABLE_DEBUG_UI)
        auto overlayRendered = m_impl->overlay->render();
        if (!overlayRendered)
            return tl::unexpected(overlayRendered.error());
#endif
        if (capture) {
            auto copied = m_impl->gpu->copyToSwapchain(m_impl->captureTarget);
            if (!copied)
                return tl::unexpected(copied.error());
        }
        frame.active = false;
        auto submitted = m_impl->gpu->submitFrame();
        if (!submitted)
            return tl::unexpected(submitted.error());
        ++stats.frames;
        if (capture) {
            auto pixels = m_impl->gpu->readback(m_impl->captureTarget);
            if (!pixels)
                return tl::unexpected(pixels.error());
            stats.capture = FrameCapture{size->width, size->height, false,
                                         static_cast<std::uint32_t>(m_impl->interface.quads.size()),
                                         std::move(*pixels)};
#if defined(SOMNIUM_ENABLE_DEBUG_UI)
            stats.capture->debugUi = true;
#endif
            auto released = m_impl->gpu->destroy(m_impl->captureTarget);
            m_impl->captureTarget = {};
            if (!released)
                return tl::unexpected(released.error());
        }
        if (frozen && !captureReady) {
            std::uint32_t requiredFrames = 1;
#if defined(SOMNIUM_ENABLE_ITERATION)
            if (!session.playing())
                requiredFrames = 2;
#endif
            captureReady = ++frozenFrames >= requiredFrames;
            if (captureReady) {
                Log::write("runtime", Log::Level::Info, "CAPTURE_READY steps={}", stats.fixedSteps);
                Log::flush();
            }
        }
        if (firstModelFrame && !sceneFrame.draws.empty()) {
            Log::write("runtime", Log::Level::Info, "First model frame presented");
            Log::flush();
            firstModelFrame = false;
        }
        stats.interpolationAlpha = interpolation;
        stats.droppedSeconds += batch->droppedSeconds;
        SOMNIUM_PROFILE_FRAME();
    }
    if (options.captureFrame && !stats.capture)
        return tl::unexpected(Error{ErrorCode::InvalidState, "Session ended before frame capture"});
#if defined(SOMNIUM_ENABLE_ITERATION)
    if (options.iterationReport) {
        auto canonical = scene::serialize(*m_impl->world, codecs);
        if (!canonical)
            return tl::unexpected(canonical.error());
        report["final"] = std::move(*canonical);
        report["playing"] = session.playing();
        report["dirty"] = editor.dirty();
        report["steps"] = stats.fixedSteps;
        stats.editorReport = report.dump(2) + "\n";
    }
#endif
    return stats;
}
} // namespace somnium::runtime
