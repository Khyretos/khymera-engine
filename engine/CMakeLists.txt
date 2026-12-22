set(ENGINE_SOURCES
    src/backends/render/vulkan/vma_impl.cpp
    # Header libraries' implementations, each in its own file (third_party_impl/stb_image.cpp says why).
    third_party_impl/stb_image.cpp
    third_party_impl/stb_image_write.cpp
    third_party_impl/cgltf.cpp
    src/backends/sdl/Window.cpp
    src/VulkanLibrary.cpp
    src/backends/render/vulkan/VulkanDevice.cpp
    src/backends/render/vulkan/GpuInfo.cpp
    src/backends/render/vulkan/VulkanSurface.cpp
    src/backends/render/vulkan/SwapChain.cpp
    src/Pipeline.cpp
    src/ShaderFile.cpp
    src/backends/render/vulkan/VulkanCommandList.cpp
    src/backends/render/vulkan/VulkanGpuDevice.cpp
    src/backends/render/vulkan/VulkanPipelineState.cpp
    src/backends/render/vulkan/VulkanPipeline.cpp
    src/backends/render/vulkan/VulkanGraphicsPipeline.cpp
    src/rhi/GlApi.cpp
    src/rhi/GlShaderCross.cpp
    src/rhi/GlDevice.cpp
    src/backends/sdl/GlFrame.cpp
    src/BigCrowd.cpp
    src/LifeSim.cpp
    src/LifeSpots.cpp
    src/LifeProfile.cpp
    src/backends/render/vulkan/Buffer.cpp
    src/Mesh.cpp
    src/Renderer.cpp
    src/backends/render/vulkan/VulkanRenderer.cpp
    src/backends/render/vulkan/VulkanRendererHeadset.cpp
    src/backends/render/vulkan/VulkanRendererFrameGen.cpp
    src/backends/render/vulkan/ApplicationVulkan.cpp
    src/backends/imgui/DebugUi.cpp
    src/backends/imgui/vulkan/DebugUiVulkan.cpp
    src/backends/imgui/GuiImGui.cpp
    src/EditorShell.cpp
    src/EditorIconNames.cpp
    src/EditorHints.cpp
    src/AssetImport.cpp
    src/Video.cpp
    src/VideoConvert.cpp
    src/VideoRecord.cpp
    src/FpsCounter.cpp
    src/EditorProps.cpp
    src/EditorData.cpp
    src/EditorView.cpp
    src/EditorWatch.cpp
    src/EditorAnim.cpp
    src/EditorGraph.cpp
    src/EditorMachine.cpp
    src/MachineDoc.cpp
    src/EffectFields.cpp
    src/SoundGraph.cpp
    src/LiveWatch.cpp
    src/UiCheck.cpp
    src/UiPages.cpp
    src/Prefab.cpp
    src/ShapeMesh.cpp
    src/PathTrace.cpp
    src/Interactions.cpp
    src/ObjectPose.cpp
    src/RmlPatch.cpp
    src/AnimEdits.cpp
    src/ClothEdits.cpp
    src/HairEdits.cpp
    src/ApiDocs.cpp
    src/Zones.cpp
    src/ZoneEdits.cpp
    src/Wires.cpp
    src/Csv.cpp
    src/Level.cpp
    src/Spline.cpp
    src/HotModule.cpp
    src/HotPe.cpp
    src/Csg.cpp
    src/Parts.cpp
    src/EngineKinds.cpp
    src/PartSync.cpp
    src/EditorClip.cpp
    src/EditorLook.cpp
    src/backends/imgui/EditorUi.cpp
    src/EditorEdits.cpp
    src/Uuid.cpp
    src/AssetIds.cpp
    src/ProjectRegistry.cpp
    src/ProjectHistory.cpp
    src/GitRepo.cpp
    src/BodyClipping.cpp
    src/ProjectHealth.cpp
    src/TriangleBvh.cpp
    src/ProbeMeshScene.cpp
    src/backends/render/vulkan/ShaderUtils.cpp
    src/Application.cpp
    src/ApplicationVideo.cpp
    src/CoverageFlush.cpp
    src/backends/sdl/RuntimeFolder.cpp
    src/LogoMesh.cpp
    src/LogoIntro.cpp
    src/backends/rmlui/vulkan/RmlVulkanRenderInterface.cpp
    src/backends/rmlui/vulkan/RmlVulkanLayers.cpp
    src/backends/rmlui/RmlFilters.cpp
    src/GameManifest.cpp
    src/EngineSettings.cpp
    src/SettingsCatalog.cpp
    src/SettingsReference.cpp
    src/ConvexPieces.cpp
    src/ModelAsset.cpp
    src/TexturePrefetch.cpp
    src/ModelShape.cpp
    src/GltfAsset.cpp
    src/Ragdoll.cpp
    src/ModelRagdoll.cpp
    src/Random.cpp
    src/Ground.cpp
    src/Wfc.cpp
    src/WfcModels.cpp
    src/VoxelField.cpp
    src/ShapeFit.cpp
    src/SolidGrid.cpp
    src/ShapeCook.cpp
    src/Isosurface.cpp
    src/WfcRecipe.cpp
    src/Gen.cpp
    src/Kit.cpp
    src/Blueprint.cpp
    src/WorldBlueprint.cpp
    src/GenDungeon.cpp
    src/DungeonTheme.cpp

    src/ColourSafe.cpp
    src/RuleBook.cpp
    src/DepGraph.cpp
    src/Process.cpp
    src/ProcessRun.cpp
    src/ProcessEdit.cpp
    src/KidsMenu.cpp
    src/ScriptProcess.cpp
    src/DepScene.cpp
    src/DepLayout.cpp
    src/RoomChoice.cpp
    src/MissionGrammar.cpp
    src/MissionSpace.cpp
    src/DungeonRules.cpp
    src/Hearing.cpp
    src/Door.cpp
    src/SceneBake.cpp
    src/BenchmarkReport.cpp
    src/BenchRecorder.cpp
    src/backends/sdl/TestHarness.cpp
    src/AssetCatalog.cpp
    src/KnownPacks.cpp
    src/SpriteCatalog.cpp
    src/Picking.cpp
    src/backends/render/vulkan/Xr.cpp
    src/backends/render/vulkan/XrHost.cpp
    src/backends/render/vulkan/ThumbnailGpu.cpp
    src/backends/render/vulkan/FluidSurfaceGpu.cpp
    src/backends/render/vulkan/BigCrowdModuleVulkan.cpp
    src/backends/render/vulkan/ModelModuleVulkan.cpp
    src/DrawOrder.cpp
    src/PlayBlocks.cpp
    src/PlayScript.cpp
    src/RulesScript.cpp
    src/TuneScript.cpp
    src/EditorPanels.cpp
    src/GameData.cpp
    src/Teams.cpp
    src/VehicleKinds.cpp
    src/Orders.cpp
    src/OrderMenus.cpp
    src/ToolWheel.cpp
    src/OrderScript.cpp
    src/OrderBridge.cpp
    src/NodeGraph.cpp
    src/MaterialGraph.cpp
    src/Diagnostic.cpp
    src/TouchGestures.cpp
    src/TouchControls.cpp
    src/HudLayout.cpp
    src/backends/rmlui/TouchOverlay.cpp
    src/backends/rmlui/HudOverlay.cpp
    src/VoxelTets.cpp
    src/ShellTets.cpp
    src/Breakables.cpp
    src/ChargedStrike.cpp
    src/LuaCharge.cpp
    src/InteriorColor.cpp
    src/FracturePattern.cpp
    src/VoronoiFracture.cpp
    src/SoftBodyLab.cpp
    src/backends/femfx/SoftBodyLabScene.cpp
    src/backends/femfx/FemfxTissue.cpp
    src/backends/femfx/FemfxVehicleCage.cpp
    src/BreakGraph.cpp
    src/RigidFracture.cpp
    src/ImpactFracture.cpp
    src/StressSolver.cpp
    src/Dents.cpp
    src/WakeZones.cpp
    src/WakeBodies.cpp
    src/AutoSeeInside.cpp
    src/VehicleFlex.cpp
    src/VehicleCage.cpp
    src/VehicleParts.cpp
    src/Structure.cpp
    src/FractureModes.cpp
    src/MaterialLibrary.cpp
    src/PropMaterials.cpp
    src/ModelMaterialOverrides.cpp
    src/ModelFaceCut.cpp
    src/Paint.cpp
    src/ShaderInfo.cpp
    src/MaterialTuning.cpp
    src/MediaInfo.cpp
    src/WorldSigns.cpp
    src/AnimEvents.cpp
    src/AnimPlayer.cpp
    src/MotionMatching.cpp
    src/animation/procedural/FootFloor.cpp
    src/Inertialization.cpp
    src/PosePops.cpp
    src/animation/procedural/FootLockTrace.cpp
    src/animation/procedural/MotionLimits.cpp
    src/animation/procedural/Balance.cpp
    src/animation/procedural/HeldArm.cpp
    src/animation/procedural/JumpArms.cpp
    src/animation/procedural/LowGap.cpp
    src/animation/procedural/MotionVerifier.cpp
    src/animation/procedural/SwordForm.cpp
    src/animation/procedural/WeaponForm.cpp
    src/animation/procedural/MotionScenario.cpp
    src/Mantle.cpp
    src/MotionWarp.cpp
    src/Animator.cpp
    src/AnimCompress.cpp
    src/Mocap.cpp
    src/Timeline.cpp
    src/WalkOut.cpp
    src/MusicDirector.cpp
    src/Rollback.cpp
    src/WorldStream.cpp
    src/Weather.cpp
    src/AnimRig.cpp
    src/Mannequin.cpp
    src/BoneAutoMap.cpp
    src/animation/procedural/FootPlacer.cpp
    src/BodyShape.cpp
    src/BodyMeasure.cpp
    src/Human.cpp
    src/HumanBodyTypes.cpp
    src/StylizedHuman.cpp
    src/HumanClothes.cpp
    src/VrmClothes.cpp
    src/HumanEyes.cpp
    src/HumanHair.cpp
    src/HumanLook.cpp
    src/HumanPack.cpp
    src/Vrm.cpp
    src/VrmSprings.cpp
    src/AnimeRenderer.cpp
    src/animation/procedural/CharacterIk.cpp
    src/TwoHandBody.cpp
    src/animation/procedural/StairGait.cpp
    src/Equipment.cpp
    src/EdgeFingers.cpp
    src/Inventory.cpp
    src/ProceduralAnim.cpp
    src/PoweredRagdoll.cpp
    src/RagdollBumps.cpp
    src/ClimbWall.cpp
    src/AssetBundle.cpp
    src/CookedFile.cpp
    src/Isolation.cpp
    src/GameNodes.cpp
    src/Climber.cpp
    src/HoldClimbPose.cpp
    src/Combat.cpp
    src/Wounds.cpp
    src/BoneCut.cpp
    src/CombatTargeting.cpp
    src/EnemyBrain.cpp
    src/Moveset.cpp
    src/UnityModelFind.cpp
    src/Hitboxes.cpp
    src/HitboxHistory.cpp
    src/HitboxView.cpp
    src/Sidekick.cpp
    src/MeshLod.cpp
    src/Hlod.cpp
    src/Lightmap.cpp
    src/ResourceGovernor.cpp
    src/DynamicResolution.cpp
    src/HardwareTarget.cpp
    src/DeviceProfile.cpp
    src/CrashGuard.cpp
    src/EditorOpenLock.cpp
    src/UiProfile.cpp
    src/FrameStats.cpp
    src/Viewports.cpp
    src/PhysicsBridge.cpp
    src/PhysicsWorld.cpp
    src/Buoyancy.cpp
    src/CameraRig.cpp
    src/FirstPersonBody.cpp
    src/SettingRefs.cpp
    src/CameraDirector.cpp
    src/DroneCamera.cpp
    src/LoadProgress.cpp
    src/LoadingTips.cpp
    src/SceneFile.cpp
    src/ai/Steering.cpp
    src/ai/Perception.cpp
    src/ai/Utility.cpp
    src/ai/BehaviorTree.cpp
    src/StateMachine.cpp
    src/ai/NavMesh.cpp
    src/ai/NavDebris.cpp
    src/ai/Sightlines.cpp
    src/ai/Crowd.cpp
    src/ai/Species.cpp
    src/ai/Emotion.cpp
    src/ai/AiWorld.cpp
    src/ai/AiScript.cpp
    src/ai/Clips.cpp
    src/ai/Learning.cpp
    src/net/BitStream.cpp
    src/net/Protocol.cpp
    src/net/Transport.cpp
    src/net/TransportRegistry.cpp
    src/net/NetSession.cpp
    src/net/BodyDeltas.cpp
    src/net/EventBatch.cpp
    src/LimbHits.cpp
    src/net/InputReplay.cpp
    src/net/AnimSync.cpp
    src/net/FloodGuard.cpp
    src/net/InterestGrid.cpp
    src/net/PlayerDeltas.cpp
    src/net/ScriptSpawns.cpp
    src/net/SecureTransport.cpp
    src/net/Relay.cpp
    src/net/RollbackLink.cpp
    src/net/TapeTransport.cpp
    src/net/WebSocket.cpp
    src/net/Matchmaking.cpp
    src/net/SyncedTables.cpp
    src/net/Storm.cpp
    src/server/ServerConfig.cpp
    src/server/ServerFiles.cpp
    src/server/ServerAccess.cpp
    src/server/Leaderboard.cpp
    src/server/RunSender.cpp
    src/server/CrashInbox.cpp
    src/server/CrashUploader.cpp
    src/server/RunVerifier.cpp
    src/server/Directory.cpp
    src/net/ServerBrowser.cpp
    src/voice/JitterBuffer.cpp
    src/storage/Store.cpp
    src/storage/MemoryStore.cpp
    src/storage/SqliteStore.cpp
    src/SaveSlots.cpp
    src/net/Authority.cpp
    src/net/Visibility.cpp
    src/GameRules.cpp
    src/License.cpp
    src/InputSanity.cpp
    src/PackSeal.cpp
    src/ContentPacks.cpp
    src/DataFile.cpp
    src/Morph.cpp
    src/FaceRig.cpp
    src/FaceCapture.cpp
    src/LodChain.cpp
    src/BackgroundJobs.cpp
    src/TerrainStream.cpp
    src/Impostor.cpp
    src/DevTools.cpp
    src/InputMap.cpp
    src/ButtonPrompts.cpp
    src/ControllerNotice.cpp
    src/DemoControls.cpp
    src/WorldButtons.cpp
    src/Interactables.cpp
    src/Callout.cpp
    src/backends/sdl/InputDevices.cpp
    src/backends/sdl/PadReader.cpp
    src/backends/sdl/WebPads.cpp
    src/HeldKeys.cpp
    src/modules/InputModule.cpp
    src/Lobby.cpp
    src/Outfit.cpp
    src/PeopleLibrary.cpp
    src/AudioMixer.cpp
    src/ImpactSynth.cpp
    src/WeaponSounds.cpp
    src/HandheldFit.cpp
    src/GunAim.cpp
    src/SoundLibrary.cpp
    src/EngineSound.cpp
    src/Tyre.cpp
    src/VehicleModel.cpp
    src/RiderFit.cpp
    src/animation/RiderPose.cpp
    src/animation/HoldInHand.cpp
    src/Footsteps.cpp
    src/RoomAcoustics.cpp
    src/WavFile.cpp
    src/modules/AudioModule.cpp
    src/modules/WebAudioOutput.cpp
    src/backends/AudioBackends.cpp
    src/backends/miniaudio/MiniaudioBackend.cpp
    src/backends/rmlui/RmlPage.cpp
    src/backends/rmlui/RmlElement.cpp
    src/ui/Overlay.cpp
    src/ui/Tools.cpp
    src/ui/Panel.cpp
    src/ui/Ring.cpp
    src/backends/sdl/UserData.cpp
    src/ui/GraphEditor.cpp
    src/ui/FormPanel.cpp
    src/ui/PlayPalette.cpp
    src/CodeSyntax.cpp
    src/CodeApiNames.cpp
    src/AiTools.cpp
    src/VirtualKeyboard.cpp
    src/CodeBuffer.cpp
    src/CodeCheck.cpp
    src/JsonForm.cpp
    src/BreakablePin.cpp
    src/CodeCppApi.cpp
    src/backends/webaudio/WebAudioBackend.cpp
    src/modules/SoundVisualizerModule.cpp
    src/ParticleFluid.cpp
    src/TaskPool.cpp
    src/MeltVolume.cpp
    src/JigglePhysics.cpp
    src/JiggleTissue.cpp
    src/AutoRig.cpp
    src/SphereImpostors.cpp
    src/Terrain.cpp
    src/TreeGrowth.cpp
    src/TreeKit.cpp
    src/CrowdShapes.cpp
    src/TerrainBrush.cpp
    src/City.cpp
    src/ScriptTerrain.cpp
    src/backends/render/vulkan/TerrainLook.cpp
    src/DayNight.cpp
    src/ScriptClock.cpp
    src/ParticleSim.cpp
    src/ParticleStep.cpp
    src/ParticleMotion.cpp
    src/ScreenGi.cpp
    src/UpscalerPlugins.cpp
    src/backends/render/vulkan/ScreenGiPass.cpp
    src/ReflectionMarch.cpp
    src/Refraction.cpp
    src/Smaa.cpp
    src/backends/render/vulkan/ClusterLightPass.cpp
    src/backends/render/vulkan/GroundMistBake.cpp
    src/Bloom.cpp
    src/Decals.cpp
    src/backends/render/vulkan/DecalTextures.cpp
    src/DepthOfField.cpp
    src/MotionBlur.cpp
    src/Occlusion.cpp
    src/HiZ.cpp
    src/ColorLut.cpp
    src/ClusteredLights.cpp
    src/ShadowRays.cpp
    src/ShadingRate.cpp
    src/backends/render/vulkan/ShadingRatePass.cpp
    src/ContactShadows.cpp
    src/AudioDiffraction.cpp
    src/TwoD.cpp
    src/AutoTile.cpp
    src/TiledMap.cpp
    src/LdtkMap.cpp
    src/AsepriteFile.cpp
    src/RigidWorld2D.cpp
    src/ScriptTwoD.cpp
    src/ScriptTwoDProject.cpp
    src/LightPortals.cpp
    src/LightProbes.cpp
    src/ProbeTransfer.cpp
    src/CloudNoise.cpp
    src/backends/render/vulkan/CloudNoiseTextures.cpp
    src/backends/render/vulkan/CloudPass.cpp
    src/backends/render/vulkan/LightProbeTextures.cpp
    src/Upscale.cpp
    src/Haptics.cpp
    src/Mods.cpp
    src/ReverbZones.cpp
    src/WindSway.cpp
    src/Taa.cpp
    src/GroundMist.cpp
    src/VolumetricFog.cpp
    src/backends/render/vulkan/BehindPass.cpp
    src/backends/render/vulkan/BloomPass.cpp
    src/backends/render/vulkan/DofPass.cpp
    src/backends/render/vulkan/MotionBlurPass.cpp
    src/backends/render/vulkan/DepthMapPass.cpp
    src/backends/render/vulkan/ColorLutTexture.cpp
    src/backends/render/vulkan/RefractionRays.cpp
    src/backends/render/vulkan/VolumetricFogPass.cpp
    src/backends/render/vulkan/ReflectionPass.cpp
    src/backends/render/vulkan/ShadowRayPass.cpp
    src/backends/render/vulkan/PathTracePass.cpp
    src/backends/render/vulkan/ContactShadowPass.cpp
    src/backends/render/vulkan/Fsr2Pass.cpp
    src/backends/render/vulkan/Fsr3Upscaler.cpp
    src/backends/render/vulkan/Fsr3FrameGen.cpp
    src/backends/render/vulkan/SmaaPass.cpp
    src/backends/render/vulkan/FxaaPass.cpp
    src/backends/render/vulkan/TaaPass.cpp
    src/backends/render/vulkan/RayScene.cpp
    src/SoftwareBvh.cpp
    src/backends/render/vulkan/SoftwareRayScene.cpp
    src/backends/render/vulkan/RaySelfTest.cpp
    src/GpuParticleRing.cpp
    src/ParticleEffects.cpp
    src/ParticleLibrary.cpp
    src/HairStrands.cpp
    src/HairCards.cpp
    src/HairRenderer.cpp
    src/ClothGpu.cpp
    src/FluidGpu.cpp
    src/MpmWater.cpp
    src/MpmWaterGpu.cpp
    src/Ocean.cpp
    src/SurfWave.cpp
    src/SurfBreakers.cpp
    src/SurfRider.cpp
    src/StallSampler.cpp
    src/VoxelLod.cpp
    src/FloatingBodies.cpp
    src/OceanRenderer.cpp
    src/GrassField.cpp
    src/FluidSurface.cpp
    src/FluidSpray.cpp
    src/backends/sdl/SystemInfo.cpp
    src/TetMeshAsset.cpp
    src/LightingBlock.cpp
    src/backends/render/vulkan/LightingBuffer.cpp
    src/ToneMap.cpp
    src/backends/render/vulkan/ColorFormats.cpp
    src/Sky.cpp
    src/EnvMap.cpp
    src/GpuSkin.cpp
    src/SkyRenderer.cpp
    src/Mood.cpp
    src/ShadowMap.cpp
    src/backends/render/vulkan/VulkanShadowMap.cpp
    src/ScriptLights.cpp
    src/ScriptFx.cpp
    src/Texture.cpp
    src/TextureStyle.cpp
    src/TextureCache.cpp
    src/backends/render/vulkan/TextureStreaming.cpp
    src/backends/render/vulkan/VirtualTexture.cpp
    src/ModelCache.cpp
    src/MaterialList.cpp
    src/backends/render/vulkan/PipelineCache.cpp
    src/GpuCulling.cpp
    src/backends/render/vulkan/GpuCuller.cpp
    src/backends/render/vulkan/HiZOcclusion.cpp
    src/TextureCompress.cpp
    src/TextureMips.cpp
    src/Ktx2.cpp
    src/MarketplaceIndex.cpp
    src/RmlTextSafety.cpp
    src/Log.cpp
    src/Printf.cpp
    src/Profiler.cpp
    src/backends/render/vulkan/QueueWait.cpp
    src/backends/render/vulkan/UploadQueue.cpp
    src/Bidi.cpp
    src/backends/sdl/Localization.cpp
    src/Accessibility.cpp
    src/Subtitles.cpp
    src/CrashReporter.cpp
    src/WorldFonts.cpp
    src/LateFiles.cpp
    src/backends/rmlui/UiText.cpp
    src/backends/rmlui/UiAccess.cpp
    src/AccessKitBridge.cpp
    src/AndroidAccess.cpp
    src/backends/render/vulkan/HardwareCheck.cpp
    src/modules/GridModule.cpp
    src/modules/XrModule.cpp
    src/modules/StatsModule.cpp
    src/modules/EditorModule.cpp
    src/modules/EditorProjectsUi.cpp
    src/modules/LiveLinkModule.cpp
    src/live/LiveServer.cpp
    src/ProjectList.cpp
    src/Installer.cpp
    src/modules/EditorShellUi.cpp
    src/modules/EditorIconPickerUi.cpp
    src/modules/EditorFilesUi.cpp
    src/modules/EditorScenesUi.cpp
    src/modules/EditorInspector.cpp
    src/modules/EditorViewport.cpp
    src/modules/EditorAnimUi.cpp
    src/modules/EditorGraphUi.cpp
    src/modules/EditorMachineUi.cpp
    src/modules/EditorClipUi.cpp
    src/modules/EditorLookUi.cpp
    src/modules/EditorWeatherUi.cpp
    src/modules/EditorWfcUi.cpp
    src/modules/EditorSearchUi.cpp
    src/modules/EditorAssistantUi.cpp
    src/modules/EditorInstallerUi.cpp
    src/modules/EditorStartUi.cpp
    src/modules/EditorVoxelUi.cpp
    src/modules/EditorTerrainUi.cpp
    src/modules/EditorTimelineUi.cpp
    src/modules/EditorBehaviourUi.cpp
    src/modules/EditorCityUi.cpp
    src/modules/EditorTwoDUi.cpp
    src/modules/EditorTwoDTools.cpp
    src/modules/EditorWorldUi.cpp
    src/modules/EditorRagdollUi.cpp
    src/modules/EditorWeaponStyleUi.cpp
    src/modules/EditorGamePanelsUi.cpp
    src/modules/EditorProceduralAnimUi.cpp
    src/modules/EditorAssetStudioUi.cpp
    src/modules/EditorClothUi.cpp
    src/modules/EditorHairUi.cpp
    src/modules/EditorFaceCaptureUi.cpp
    src/modules/EditorCrowdUi.cpp
    src/modules/EditorDocsUi.cpp
    src/modules/EditorManualUi.cpp
    src/modules/EditorAiUi.cpp
    src/modules/EditorZonesUi.cpp
    src/modules/EditorWiresUi.cpp
    src/modules/EditorSurfUi.cpp
    src/modules/EditorHouseUi.cpp
    src/modules/EditorTownUi.cpp
    src/modules/EditorLevelUi.cpp
    src/modules/EditorJointsUi.cpp
    src/modules/DayNightModule.cpp
    src/modules/DevConsoleModule.cpp
    src/DevConsole.cpp
    src/ScriptConsole.cpp
    src/modules/EditorJointGizmos.cpp
    src/modules/EditorPiecesUi.cpp
    src/modules/EditorPathsUi.cpp
    src/modules/EditorProjectUi.cpp
    src/modules/EditorThingsUi.cpp
    src/modules/EditorLightsUi.cpp
    src/modules/EditorWatchUi.cpp
    src/modules/EditorBuilderUi.cpp src/modules/EditorPrefabUi.cpp src/modules/EditorAddUi.cpp src/modules/EditorInteractUi.cpp src/modules/EditorSurfaceUi.cpp src/modules/EditorGeneratedUi.cpp src/modules/EditorBlueprintUi.cpp src/modules/EditorWorldBlueprintUi.cpp src/modules/EditorCityPlansUi.cpp
    src/modules/EditorEventsUi.cpp
    src/modules/EditorLodUi.cpp
    src/modules/EditorPathTraceUi.cpp
    src/modules/EditorKitUi.cpp
    src/modules/EditorSoundUi.cpp
    src/modules/EditorEffectsUi.cpp
    src/modules/EditorDependenciesUi.cpp
    src/modules/EditorProcessUi.cpp
    src/backends/sdl/InputKeys.cpp
    src/backends/sdl/InputEvent.cpp
    src/backends/sdl/RawEvent.cpp
    src/backends/sdl/VirtualPad.cpp
    src/modules/EditorCodeUi.cpp
    src/modules/EditorLsp.cpp
    src/modules/EditorViews.cpp
    src/modules/EditorAssetUi.cpp
    src/modules/EditorFileDetailsUi.cpp
    src/modules/EditorMaterialUi.cpp
    src/modules/EditorHintsUi.cpp src/modules/EditorPadUi.cpp
    src/modules/EditorImportUi.cpp
    src/modules/EditorOwnCopyUi.cpp
    src/modules/EditorUnsaved.cpp
    src/modules/EditorObjectUi.cpp
    src/modules/EditorMediaUi.cpp
    src/modules/EditorRewindUi.cpp
    src/modules/EditorStudioUi.cpp
    src/modules/EditorStudioTabs.cpp
    src/modules/EditorSourceControlUi.cpp
    src/modules/EditorExportUi.cpp
    src/modules/EditorUiTab.cpp
    src/modules/ParticleModule.cpp
    src/modules/CharacterCreatorModule.cpp
    src/modules/OrbitCameraModule.cpp
    src/modules/DroneCameraModule.cpp
    src/modules/LoadingBarModule.cpp
    src/modules/DemoControlsModule.cpp
    src/modules/VirtualInputModule.cpp
    src/modules/AssetWarningModule.cpp
    src/AssetWarnings.cpp
    src/modules/InGameCodeModule.cpp
    src/backends/rmlui/UiModule.cpp
    src/modules/MarketplaceUiModule.cpp
    src/modules/LightingControlsModule.cpp
    src/modules/LobbyModule.cpp
    src/modules/TeamsModule.cpp
    src/modules/OrderModule.cpp
    src/modules/DemoPanelModule.cpp
    src/modules/GameShellModule.cpp
    src/modules/InputScreenModule.cpp
    src/modules/InteractionModule.cpp
    src/modules/CalloutModule.cpp
    src/modules/GameShellDetail.cpp
    src/modules/GameShellControllerNotice.cpp
    src/modules/MaterialGridModule.cpp
    src/modules/DebugControlModule.cpp
    src/backends/femfx/PhysicsModule.cpp
    src/backends/femfx/PhysicsModuleBridge.cpp
    src/backends/femfx/PhysicsModuleRubble.cpp
    src/backends/femfx/PhysicsModuleMotion.cpp
    src/modules/SettingsModule.cpp
    src/modules/BigCrowdModule.cpp
    src/BigCrowdGl.cpp
    src/modules/ModelModule.cpp
    src/modules/ThumbnailModule.cpp
    src/Thumbnails.cpp
    src/modules/DebugDrawModule.cpp
)

set(ENGINE_HEADERS
    include/khy/Window.h
    include/khy/Mannequin.h
    src/backends/render/vulkan/VulkanDevice.h
    src/backends/render/vulkan/SwapChain.h
    include/khy/Pipeline.h
    include/khy/GlFrame.h
    src/backends/render/vulkan/Buffer.h
    include/khy/Mesh.h
    include/khy/Renderer.h
    include/khy/VirtualTextureSettings.h
    src/backends/render/vulkan/VulkanCheck.h
    src/DebugUi.h
    src/backends/imgui/ImGuiRenderer.h
    src/backends/imgui/vulkan/DebugUiVulkan.h
    src/backends/render/vulkan/ShaderUtils.h
    include/khy/Module.h
    include/khy/LogoMesh.h
    src/LogoIntro.h
    include/khy/EngineError.h
    include/khy/Capabilities.h
    include/khy/Application.h
    src/backends/rmlui/vulkan/RmlVulkanRenderInterface.h
    include/khy/GameManifest.h
    include/khy/EngineSettings.h
    include/khy/ModelAsset.h
    include/khy/Ragdoll.h
    include/khy/ModelRagdoll.h
    include/khy/BenchmarkReport.h
    include/khy/BenchRecorder.h
    include/khy/CookedFile.h
    include/khy/AssetCatalog.h
    include/khy/KnownPacks.h
    include/khy/SpriteCatalog.h
    include/khy/Picking.h
    include/khy/PlayBlocks.h
    include/khy/Orders.h
    include/khy/OrderScript.h
    include/khy/OrderBridge.h
    include/khy/TouchGestures.h
    include/khy/TouchControls.h
    include/khy/VoxelTets.h
    include/khy/TerrainBrush.h
    include/khy/City.h
    include/khy/Breakables.h
    include/khy/InteriorColor.h
    include/khy/FracturePattern.h
    include/khy/ParticleFluid.h
    include/khy/TaskPool.h
    include/khy/FluidGpu.h
    include/khy/MpmWater.h
    include/khy/MpmWaterGpu.h
    include/khy/WaterBodyLink.h
    include/khy/MeltVolume.h
    include/khy/StressSolver.h
    include/khy/Dents.h
    include/khy/WakeZones.h
    include/khy/WakeBodies.h
    include/khy/AutoSeeInside.h
    include/khy/LifeSpots.h
    include/khy/Projectiles.h
    include/khy/MeltPieces.h
    include/khy/SphereImpostors.h
    include/khy/Ocean.h
    include/khy/FloatingBodies.h
    include/khy/OceanRenderer.h
    include/khy/FluidSurface.h
    include/khy/Footsteps.h
    include/khy/RoomAcoustics.h
    include/khy/Thumbnails.h
    include/khy/Platform.h
    include/khy/HardwareTarget.h
    include/khy/modules/ThumbnailModule.h
    include/khy/TetMeshAsset.h
    include/khy/LightingBlock.h
    include/khy/ShadowMap.h
    include/khy/Texture.h
    include/khy/TextureCache.h
    include/khy/ModelCache.h
    src/backends/render/vulkan/PipelineCache.h
    include/khy/GpuCulling.h
    include/khy/DrawGroups.h
    include/khy/MarketplaceIndex.h
    include/khy/ContentPacks.h
    include/khy/DataFile.h
    include/khy/RmlTextSafety.h
    include/khy/Log.h
    include/khy/Printf.h
    include/khy/HardwareCheck.h
    include/khy/modules/GridModule.h
    include/khy/modules/StatsModule.h
    include/khy/modules/ParticleModule.h
    include/khy/modules/OrbitCameraModule.h
    include/khy/modules/UiModule.h
    include/khy/modules/SettingsModule.h
    include/khy/modules/ModelModule.h
    include/khy/modules/DebugDrawModule.h
    include/khy/modules/MarketplaceUiModule.h
    include/khy/modules/LightingControlsModule.h
    include/khy/modules/DemoPanelModule.h
    include/khy/modules/DemoControlsModule.h
    include/khy/modules/VirtualInputModule.h
    include/khy/modules/AssetWarningModule.h
    include/khy/AssetWarnings.h
    include/khy/modules/InGameCodeModule.h
    include/khy/modules/InputScreenModule.h
    include/khy/modules/GameShellModule.h
    include/khy/modules/MaterialGridModule.h
    include/khy/modules/DebugControlModule.h
    include/khy/modules/PhysicsModule.h
    include/khy/Material.h
)

# The OS services SDL3 doesn't cover (khy/Platform.h, docs/PLATFORMS.md)
# come from one backend folder. The public one covers desktop and mobile;
# a licensed console developer points this at their private backend.
set(KHY_PLATFORM_BACKEND_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/desktop" CACHE PATH
    "Folder with the khy::platform backend (a backend.cmake plus its sources). See docs/PLATFORMS.md.")
if(NOT EXISTS "${KHY_PLATFORM_BACKEND_DIR}/backend.cmake")
    message(FATAL_ERROR "KHY_PLATFORM_BACKEND_DIR='${KHY_PLATFORM_BACKEND_DIR}' has no backend.cmake (see docs/PLATFORMS.md)")
endif()
include("${KHY_PLATFORM_BACKEND_DIR}/backend.cmake")
if(NOT KHY_PLATFORM_BACKEND_SOURCES)
    message(FATAL_ERROR "${KHY_PLATFORM_BACKEND_DIR}/backend.cmake did not set KHY_PLATFORM_BACKEND_SOURCES")
endif()

add_library(khy_engine STATIC ${ENGINE_SOURCES} ${ENGINE_HEADERS} ${KHY_PLATFORM_BACKEND_SOURCES})
if(KHY_UNITY_BUILD)
    # Task 110: combined units of 16 files for clean builds and CI. A file that cannot share a unit (helpers or types in its anonymous
    # namespace named like another file's, a header library's implementation, a type with internal linkage in a class) is built on its
    # own: the list below. Trim it by renaming a file's private helpers; docs/BUILDING.md "Unity build" says how.
    set(KHY_UNITY_SKIP
        src/net/PlayerDeltas.cpp # its anonymous helpers share names with BodyDeltas.cpp's
        src/AnimEdits.cpp
        src/AnimPlayer.cpp
        src/AnimRig.cpp
        src/AnimeRenderer.cpp
        src/AssetCatalog.cpp
        src/BodyShape.cpp
        src/CameraDirector.cpp
        src/CameraRig.cpp
        src/ClimbWall.cpp
        src/ClothEdits.cpp
        src/CodeCheck.cpp
        src/CodeSyntax.cpp
        src/DayNight.cpp
        src/Decals.cpp
        src/DepGraph.cpp
        src/DepLayout.cpp
        src/EdgeFingers.cpp
        src/Equipment.cpp
        src/HairEdits.cpp
        src/Haptics.cpp
        src/HardwareTarget.cpp
        src/DeviceProfile.cpp
        src/CrashGuard.cpp
        src/Hitboxes.cpp
        src/HumanEyes.cpp
        src/HumanPack.cpp
        src/KnownPacks.cpp
        src/Level.cpp
        src/LightProbes.cpp
        src/LogoIntro.cpp
        src/MpmWaterGpu.cpp
        src/MusicDirector.cpp
        src/OrderScript.cpp
        src/PlayScript.cpp
        src/PoweredRagdoll.cpp
        src/ProbeTransfer.cpp
        src/ProceduralAnim.cpp
        src/ReverbZones.cpp
        src/Rollback.cpp
        src/RulesScript.cpp
        src/ScriptBehavior.cpp
        src/ScriptCombat.cpp
        src/ScriptGen.cpp
        src/ScriptMusic.cpp
        src/ScriptStateMachine.cpp
        src/ScriptTimeline.cpp
        src/SpriteCatalog.cpp
        src/StylizedHuman.cpp
        src/Timeline.cpp
        src/TuneScript.cpp
        src/Vrm.cpp
        src/VrmClothes.cpp
        src/VrmSprings.cpp
        src/Weather.cpp
        src/WorldFonts.cpp
        src/ZoneEdits.cpp
        src/ai/Clips.cpp
        src/ai/Emotion.cpp
        src/ai/NavMesh.cpp
        src/ai/NavDebris.cpp
        src/ai/Sightlines.cpp
        src/ai/Perception.cpp
        src/ai/Species.cpp
        src/ai/Utility.cpp
        src/animation/procedural/CharacterIk.cpp
        src/animation/procedural/FootPlacer.cpp
        src/animation/procedural/HeldArm.cpp
        src/animation/procedural/JumpArms.cpp
        src/animation/procedural/LowGap.cpp
        src/animation/procedural/MotionVerifier.cpp
        src/animation/procedural/SwordForm.cpp
        src/animation/procedural/WeaponForm.cpp
        src/animation/procedural/StairGait.cpp
        src/backends/enet/EnetTransport.cpp
        src/backends/jolt/JoltWorld.cpp
        src/backends/render/vulkan/DecalTextures.cpp
        src/backends/render/vulkan/Fsr2Pass.cpp
        src/backends/render/vulkan/HiZOcclusion.cpp
        src/backends/render/vulkan/PathTracePass.cpp
        src/backends/render/vulkan/ReflectionPass.cpp
        src/backends/render/vulkan/ShadingRatePass.cpp
        src/backends/render/vulkan/ShadowRayPass.cpp
        src/backends/render/vulkan/VirtualTexture.cpp
        src/backends/render/vulkan/VulkanRenderer.cpp
        src/backends/render/vulkan/vma_impl.cpp
        src/backends/sdl/Localization.cpp
        src/live/LiveServer.cpp
        src/modules/CharacterCreatorModule.cpp
        src/modules/EditorAddUi.cpp
        src/modules/EditorAnimUi.cpp
        src/modules/EditorBlueprintUi.cpp
        src/modules/EditorBuilderUi.cpp
        src/modules/EditorClipUi.cpp
        src/modules/EditorCodeUi.cpp
        src/modules/EditorCrowdUi.cpp
        src/modules/EditorGraphUi.cpp
        src/modules/EditorInspector.cpp
        src/modules/EditorInstallerUi.cpp
        src/modules/EditorInteractUi.cpp
        src/modules/EditorLodUi.cpp
        src/modules/EditorLookUi.cpp
        src/modules/EditorMachineUi.cpp
        src/modules/EditorManualUi.cpp
        src/modules/EditorPrefabUi.cpp
        src/modules/EditorProcessUi.cpp
        src/modules/EditorProjectsUi.cpp
        src/modules/EditorShellUi.cpp
        src/modules/EditorStartUi.cpp
        src/modules/EditorSurfaceUi.cpp
        src/modules/EditorTwoDTools.cpp
        src/modules/EditorTwoDUi.cpp
        src/modules/EditorUiTab.cpp
        src/modules/EditorViews.cpp
        src/modules/EditorWatchUi.cpp
        src/modules/EditorWeatherUi.cpp
        src/modules/EditorWorldBlueprintUi.cpp
        src/modules/GameShellModule.cpp
        src/modules/InputScreenModule.cpp
        src/modules/InteractionModule.cpp
        src/modules/CalloutModule.cpp
        src/modules/LiveLinkModule.cpp
        src/modules/LoadingBarModule.cpp
        src/modules/LobbyModule.cpp
        src/net/Relay.cpp
        src/net/RollbackLink.cpp
        src/net/SecureTransport.cpp
        src/net/SyncedTables.cpp
        src/net/TapeTransport.cpp
        src/net/WebSocketTransport.cpp
        src/rhi/GlDevice.cpp
        src/server/CrashInbox.cpp
        src/server/Leaderboard.cpp
        src/ui/FormPanel.cpp
        src/ui/GraphEditor.cpp
        src/ui/PlayPalette.cpp
        third_party_impl/cgltf.cpp
        third_party_impl/stb_image.cpp
        third_party_impl/stb_image_write.cpp
        src/Felling.cpp # task 180: private helpers (kPi, clipMesh, addFace...)
        src/FellingWorld.cpp
        src/ScriptFelling.cpp
        src/VehicleFlex.cpp # task 200: private helpers (Tri, length2, smooth01...)
        src/RagdollBumps.cpp # task 176: private helpers (onSegment...)
        src/Wounds.cpp # task 186: private helpers (lower, has, endsWith, sideOf)
        src/VehicleCage.cpp # task 200 step 2: private helpers (SpringCage)
        src/VehicleParts.cpp # (lower, inBox, outside, doorName)
        src/backends/femfx/FemfxVehicleCage.cpp # (toG, toF, oneThread... as FemfxTissue.cpp)
    )
    set_source_files_properties(${KHY_UNITY_SKIP} PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
    set_target_properties(khy_engine PROPERTIES UNITY_BUILD ON UNITY_BUILD_BATCH_SIZE 16)
endif()

# The Khymera Engine icon (every window and taskbar) and the loading screen's
# logo: made from assets/branding/ by tools/branding/make_icons.py
# (docs/BRANDING.md) and embedded into the engine at configure time (re-run
# automatically when they change), so every game gets them without shipping
# or locating a file.
function(khy_embed_png FILE SYMBOL)
    set(_png ${CMAKE_SOURCE_DIR}/assets/branding/generated/${FILE})
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_png})
    file(READ ${_png} _hex HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _bytes "${_hex}")
    set(_cpp ${CMAKE_CURRENT_BINARY_DIR}/generated/${SYMBOL}.cpp)
    file(WRITE ${_cpp}.new
        "// Generated from assets/branding/generated/${FILE} by engine/CMakeLists.txt.\n"
        "#include <cstddef>\n"
        "namespace khy { extern const unsigned char k${SYMBOL}Png[] = { ${_bytes} };\n"
        "extern const std::size_t k${SYMBOL}PngSize = sizeof(k${SYMBOL}Png); }\n")
    configure_file(${_cpp}.new ${_cpp} COPYONLY)
    target_sources(khy_engine PRIVATE ${_cpp})
endfunction()
khy_embed_png(app-128.png EngineIcon)
khy_embed_png(splash-logo.png SplashLogo)
# Kreative Kompas's own signature (its logo and name), under the loading screen's motto.
khy_embed_png(kk-signature-dark.png KompasSignature)
# The engine's own UI pages (task 158-12): the menus every game gets
# (GameShellModule) and the demo panel (DemoPanelModule) are .rml files in
# engine/ui/, so the editor's UI tab and any text editor can show and change
# them. They are built into the engine here too (bytes, re-run when a file
# changes), so a game that ships without the source folder still has them;
# developer builds read the file itself (khy/UiPages.h).
set(KHY_UI_PAGES game_shell demo_panel demo_panel_live input_screen vehicle_hud)
set(_khy_ui_arrays "")
set(_khy_ui_lookup "")
foreach(_page ${KHY_UI_PAGES})
    set(_file ${CMAKE_CURRENT_SOURCE_DIR}/ui/${_page}.rml)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_file})
    file(READ ${_file} _hex HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _bytes "${_hex}")
    string(APPEND _khy_ui_arrays "const unsigned char k_${_page}[] = { ${_bytes} 0x00 };\n")
    string(APPEND _khy_ui_lookup "    if (name == \"${_page}\") return reinterpret_cast<const char*>(k_${_page});\n")
endforeach()
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/generated/UiPagesEmbedded.cpp.new
    "// Generated from engine/ui/*.rml by engine/CMakeLists.txt.\n"
    "#include <string_view>\n"
    "namespace khy::uipages {\nnamespace {\n${_khy_ui_arrays}} // namespace\n"
    "const char* embedded(std::string_view name) {\n${_khy_ui_lookup}    return nullptr;\n}\n} // namespace khy::uipages\n")
configure_file(${CMAKE_CURRENT_BINARY_DIR}/generated/UiPagesEmbedded.cpp.new ${CMAKE_CURRENT_BINARY_DIR}/generated/UiPagesEmbedded.cpp COPYONLY)
target_sources(khy_engine PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated/UiPagesEmbedded.cpp)
target_compile_definitions(khy_engine PRIVATE KHY_UI_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/ui")
# Developer builds read the page from the build's own runtime/ui/ (R7: a program reads only its own folder and
# runtime/, never the source checkout). The copy is made again whenever the source file changes.
foreach(_page ${KHY_UI_PAGES})
    engine_copy_runtime_file(khy_engine ${CMAKE_CURRENT_SOURCE_DIR}/ui/${_page}.rml ui/${_page}.rml)
endforeach()
# On Windows the .exe files carry the icon too: khy_add_game adds
# assets/branding/generated/app.rc to each game (not an INTERFACE source here,
# which would also land in a game that brings its own .rc: two icon sets,
# a link error with MSVC).
if(WIN32)
    enable_language(RC)
endif()

# The startup intro (khy::LogoIntro) and the sky (khy::SkyRenderer) can run
# in every game, so their shaders and the title font ship with the engine
# rather than with each game. So do the cloth pair search (khy::ClothGpu),
# the liquid's neighbour search (khy::FluidGpu), water (khy::MpmWaterGpu),
# GPU skinning (khy::ModelModule), the UI layers' filters
# (khy::RmlVulkanRenderInterface), the tone-map pass (khy::Renderer) and
# particle effects (khy::ParticleEffects: Lua's fx.* works in every game).
foreach(shader see_through_fade.frag logo.vert logo.frag logo_backdrop.vert logo_backdrop.frag splash_art.vert splash_art.frag sky.vert sky.frag cloth_pairs.comp fluid_neighbours.comp mpm_p2g.comp mpm_p2g_tiled.comp mpm_sort_count.comp mpm_sort_scan.comp mpm_sort_scatter.comp mpm_grid.comp mpm_bodies.comp mpm_g2p.comp skin.comp gpu_cull.comp hiz_build.comp
               rml_fullscreen.vert rml_filter.frag rml_layer.frag tonemap_post.frag xr_mirror.frag screen_gi.comp screen_gi_ms.comp screen_ao.comp screen_ao_ms.comp screen_gin.comp screen_gin_ms.comp fxaa.comp cmaa.comp reflect.comp reflect_ms.comp ray_reflect.comp ray_reflect_ms.comp path_trace.comp ray_selftest.comp behind.comp behind_ms.comp translucent_absorb.frag translucent_light.frag translucent_refract.frag translucent_refract_rays.frag volumetric_scatter.comp volumetric_integrate.comp ground_mist_bake.comp ocean.vert ocean.frag clouds.comp smaa_edges.comp smaa_weights.comp smaa_blend.comp taa.comp taa_ms.comp shadow_rays.comp shadow_rays_ms.comp shadow_rays_sw.comp shadow_rays_sw_ms.comp sw_refit.comp sw_gather.comp sw_selftest.comp contact_shadows.comp contact_shadows_ms.comp motion_vectors.comp motion_objects.vert motion_objects.frag cluster_lights.comp bloom_down.comp bloom_up.comp dof_focus.comp dof_focus_ms.comp dof_half.comp dof_half_ms.comp dof_gather.comp dof_composite.comp dof_composite_ms.comp motion_blur.comp motion_blur_ms.comp effect_step.comp effect_step_ms.comp depth_map.comp depth_map_ms.comp shading_rate.comp
               motion_instanced.vert model_feedback.frag model_fade.frag effect.vert effect_gpu.vert effect_trail.vert effect_trail_gpu.vert effect_trail.frag effect_sort.comp effect_smoke.frag effect_spark.frag effect_glow.frag effect_haze.frag effect_flake.frag effect_ring.frag effect_spray.frag sprite2d.vert sprite2d.frag
               terrain_vt.frag terrain_vt_bake.vert terrain_vt_bake.frag vt_pack_bc3.comp grass.vert grass.frag voxel_ground.frag lightmapped.frag)
    engine_add_shader(khy_engine ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# The GL tier's variants (docs/plans/rhi.md R2): the lit shaders without storage buffers or compute-made images.
foreach(shader sky.frag cube.frag model.frag model_fade.frag model_toon.frag terrain.frag voxel_ground.frag ocean.frag grass.frag glow.frag cloth.frag translucent_absorb.frag translucent_light.frag see_through_fade.frag sprite2d.frag
               effect.vert effect_trail.vert effect_smoke.frag effect_spark.frag effect_glow.frag effect_flake.frag effect_ring.frag effect_spray.frag effect_trail.frag impostor.frag crowd.vert crowd_shadow.vert lightmapped.frag)
    engine_add_gl_shader(khy_engine ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
engine_copy_runtime_file(khy_engine ${CMAKE_SOURCE_DIR}/assets/fonts/NotoSans-Bold.ttf assets/fonts/NotoSans-Bold.ttf)
# The brand's faces for the intro and loading screen (docs/BRANDING.md), with their licence.
foreach(font SairaCondensed-BlackItalic.ttf Saira-Regular.ttf Saira-OFL.txt)
    engine_copy_runtime_file(khy_engine ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()
# The icon as a file, for the desktop entry `khy install-icon` and the installer
# write (the window's own copy is built in, Window.cpp), and the mark the
# editor draws at each size (tools/branding/make_icons.py).
engine_copy_runtime_file(khy_engine ${CMAKE_SOURCE_DIR}/assets/branding/generated/app-512.png assets/branding/app-512.png)
foreach(theme dark light)
    engine_copy_runtime_file(khy_engine ${CMAKE_SOURCE_DIR}/assets/branding/generated/logo-${theme}.png assets/branding/logo-${theme}.png)
    engine_copy_runtime_file(khy_engine ${CMAKE_SOURCE_DIR}/assets/branding/generated/kk-signature-${theme}.png assets/branding/kk-signature-${theme}.png)
endforeach()
foreach(size 16 20 24 28 32 40 48 56 64 72 80 96 128 160 192 256 512)
    foreach(theme dark light)
        engine_copy_runtime_file(khy_engine ${CMAKE_SOURCE_DIR}/assets/branding/generated/mark-${theme}-${size}.png assets/branding/mark-${theme}-${size}.png)
    endforeach()
endforeach()
# The developer UI's and live editor's fonts (khy/EditorUi.h): text (Inter, Noto Sans), code (Fira Code) and the four icon sets.
foreach(font Inter-Regular.ttf Inter-SemiBold.ttf NotoSans-Regular.ttf FiraCode-Regular.ttf tabler-icons.ttf tabler-icons-filled.ttf MaterialIcons-Regular.ttf SymbolsNerdFontMono-Regular.ttf)
    engine_copy_runtime_file(khy_engine ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()
# Languages (docs/LOCALIZATION.md): the engine's own string tables, and the fonts the Arabic and
# Hebrew ones need (loaded as fallback faces by khy::UiModule). Every game gets them.
foreach(font NotoSansArabic-Regular.ttf NotoSansHebrew-Regular.ttf)
    engine_copy_runtime_file(khy_engine ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()
# Thai and the Indic scripts (small Noto fonts, shipped), and the Noto Sans CJK collection when it was
# fetched (build-setup/cmake/world_fonts.cmake): the UI's fallback faces for every language (khy/WorldFonts.h, ENG-F84).
foreach(script Thai Devanagari Bengali Gurmukhi Gujarati Oriya Tamil Telugu Kannada Malayalam Sinhala)
    engine_copy_runtime_file(khy_engine ${CMAKE_SOURCE_DIR}/assets/fonts/NotoSans${script}-Regular.ttf assets/fonts/NotoSans${script}-Regular.ttf)
endforeach()
if(KHY_CJK_FONT_FILE)
    engine_copy_runtime_file(khy_engine ${KHY_CJK_FONT_FILE} assets/fonts/NotoSansCJK-Regular.ttc)
endif()
file(GLOB KHY_LOCALE_FILES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/assets/locales/*.json)
foreach(locale ${KHY_LOCALE_FILES})
    get_filename_component(locale_name ${locale} NAME)
    engine_copy_runtime_file(khy_engine ${locale} assets/locales/${locale_name})
endforeach()
# Quaternius' CC0 mannequin and its animations (docs/DEPENDENCIES.md): a
# character without art is this, never a block, in every build and download.
engine_copy_runtime_file(khy_engine ${CMAKE_SOURCE_DIR}/assets/animations/UAL1_Standard.fbx assets/animations/UAL1_Standard.fbx)
# The one clip of volume 2's free edition the starter character climbs 1 m ledges with (CC0; assets/animations/starter/).
foreach(clips UAL2_Starter_RM.fbx UAL2_Starter-LICENSE.txt)
    engine_copy_runtime_file(khy_engine ${CMAKE_SOURCE_DIR}/assets/animations/starter/${clips} assets/animations/${clips})
endforeach()
khy_add_moods(khy_engine) # assets/moods and the CC0 skies (build-setup/cmake/skies.cmake)

# Button prompt glyphs (khy/ButtonPrompts.h, Xelu's CC0 pack): the sets the
# engine shows go next to every executable, as assets/prompts/xelu/<set>/.
# The rest of the pack (older consoles, VR) stays in the repo for games
# that want it.
set(KHY_PROMPT_SETS keyboard_dark keyboard_light xbox_series ps5 switch steam_deck others/steam others/gestures)
set(_khy_prompt_files ${CMAKE_SOURCE_DIR}/assets/prompts/xelu/LICENSE.txt)
set(_khy_prompt_copy)
set(_khy_prompt_copies ${KHY_RUNTIME_DIR}/assets/prompts/xelu/LICENSE.txt)
foreach(set IN LISTS KHY_PROMPT_SETS)
    file(GLOB _pngs CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/assets/prompts/xelu/${set}/*.png)
    list(APPEND _khy_prompt_files ${_pngs})
    foreach(png IN LISTS _pngs)
        get_filename_component(name ${png} NAME)
        list(APPEND _khy_prompt_copies ${KHY_RUNTIME_DIR}/assets/prompts/xelu/${set}/${name})
    endforeach()
    list(APPEND _khy_prompt_copy COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/assets/prompts/xelu/${set} ${KHY_RUNTIME_DIR}/assets/prompts/xelu/${set})
endforeach()
set(_khy_prompt_stamp ${CMAKE_CURRENT_BINARY_DIR}/prompt_glyphs.stamp)
add_custom_command(
    OUTPUT ${_khy_prompt_stamp}
    BYPRODUCTS ${_khy_prompt_copies} # a copy that was deleted is made again
    ${_khy_prompt_copy}
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/assets/prompts/xelu/LICENSE.txt
        ${KHY_RUNTIME_DIR}/assets/prompts/xelu/LICENSE.txt
    COMMAND ${CMAKE_COMMAND} -E touch ${_khy_prompt_stamp}
    DEPENDS ${_khy_prompt_files}
    COMMENT "Copying button prompt glyphs"
)
add_custom_target(khy_prompt_glyphs DEPENDS ${_khy_prompt_stamp})
# The controller pictures on the controller connected card (G1001 r2, Kenney's Input Prompts, CC0: assets/prompts/kenney/).
file(GLOB _khy_kenney_devices CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/assets/prompts/kenney/devices/*.png)
foreach(png IN LISTS _khy_kenney_devices)
    get_filename_component(name ${png} NAME)
    engine_copy_runtime_file(khy_engine ${png} assets/prompts/kenney/devices/${name})
endforeach()
engine_copy_runtime_file(khy_engine ${CMAKE_SOURCE_DIR}/assets/prompts/kenney/License.txt assets/prompts/kenney/License.txt)
add_dependencies(khy_engine khy_prompt_glyphs)

target_include_directories(khy_engine PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
# The Vulkan backend (docs/BACKENDS.md "Render"): the only folder that includes Vulkan, volk or VMA. Games and
# demos never see it; the backend's own tests and tools link khy_render_vulkan to reach its headers.
add_library(khy_render_vulkan INTERFACE)
target_include_directories(khy_render_vulkan INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src/backends/render/vulkan ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(khy_render_vulkan INTERFACE volk GPUOpen::VulkanMemoryAllocator)
target_compile_definitions(khy_render_vulkan INTERFACE VK_NO_PROTOTYPES) # volk owns all Vulkan function pointers
target_link_libraries(khy_engine PRIVATE khy_render_vulkan)
target_include_directories(khy_engine PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(khy_engine PRIVATE yaml-cpp::yaml-cpp) # khy/DataFile.h only
target_link_libraries(khy_engine PRIVATE meshoptimizer) # khy/MeshLod.h only
target_link_libraries(khy_engine PRIVATE khy_rmlui_harfbuzz) # the UI's font engine: shaped text in every script (ENG-F84)
target_link_libraries(khy_engine PRIVATE ${CMAKE_DL_LIBS}) # khy/HotModule.h: dlopen for hot modules
target_link_libraries(khy_engine PRIVATE khy_spirv_cross) # the GL backend's shaders (khy/rhi/GlDevice.h)
target_link_libraries(khy_engine PRIVATE khy_rmlui_gl3) # the game UI on the GL tier (UiModule)
target_link_libraries(khy_engine PRIVATE box2d) # khy/RigidWorld2D.h only (2D rigid bodies)
target_link_libraries(khy_engine PRIVATE xatlas) # khy/Lightmap.h only (the lightmap unwrap)
# cgltf (MIT, one vendored header, third_party/cgltf/KHY_VENDORED.md): glTF 2.0
# import in src/GltfAsset.cpp, VRM avatars in src/Vrm.cpp. SYSTEM: its warnings are not ours.
target_include_directories(khy_engine SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/cgltf)
# tinybvh (MIT, vendored headers, third_party/tinybvh/KHY_VENDORED.md): BVH builds
# for software ray tracing in src/SoftwareBvh.cpp. SYSTEM: its warnings are not ours.
target_include_directories(khy_engine SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/tinybvh)
# HFSM2 (MIT, one vendored header, third_party/hfsm2/KHY_VENDORED.md): the compile-time
# state machine for game C++ whose machine never changes shape (docs/STATE_MACHINES.md).
# PUBLIC so games and modules can #include <hfsm2/machine.hpp>. SYSTEM: its warnings are not ours.
target_include_directories(khy_engine SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/hfsm2/include)

# The tool UI's library stays inside the engine (khy/Gui.h is its API): games and modules cannot include it.
target_link_libraries(khy_engine PRIVATE imgui khy_imguizmo)
# Import (khy/AssetImport.h): unzipping (miniz) and reading .webp pictures (libwebp). Only src/AssetImport.cpp uses them.
target_link_libraries(khy_engine PRIVATE miniz webp webpdemux)
if(KHY_ENABLE_OPUS_FILES)
    target_link_libraries(khy_engine PRIVATE khy_opusfile) # .opus sound files (MiniaudioBackend.cpp)
    target_compile_definitions(khy_engine PRIVATE KHY_HAVE_OPUSFILE=1)
endif()
if(KHY_ENABLE_VIDEO)
    # AV1 WebM video (khy/Video.h): dav1d and libwebm. Only src/Video.cpp uses them.
    target_link_libraries(khy_engine PRIVATE khy_dav1d khy_libwebm)
    target_compile_definitions(khy_engine PRIVATE KHY_HAVE_VIDEO=1)
endif()
if(KHY_ENABLE_VIDEO_RECORDING)
    # Recording AV1 WebM (khy/Video.h Recorder): SVT-AV1, and Opus for the sound. Only src/VideoRecord.cpp uses them.
    target_link_libraries(khy_engine PRIVATE khy_svtav1 opus)
    target_compile_definitions(khy_engine PRIVATE KHY_HAVE_VIDEO_RECORDING=1)
endif()
target_link_libraries(khy_engine PUBLIC
    SDL3::SDL3
    glm::glm
    stb
    RmlUi::Core
    nlohmann_json::nlohmann_json
    khy_sqlite
    khy_recast
    khy_genann
    ufbx
    spdlog::spdlog
    khy_miniaudio
    khy_monocypher
    khy_flatbuffers
    khy_bc7enc
    khy_astcenc
)

if(TARGET khy_fsr2)
    target_link_libraries(khy_engine PRIVATE khy_fsr2) # FSR 2 (ENG-F14); Fsr2Pass falls back to FSR 1 without it
endif()
if(TARGET khy_fsr3)
    target_link_libraries(khy_engine PRIVATE khy_fsr3) # FSR 3.1 (ENG-F14); FSR 2 without it
endif()

target_compile_definitions(khy_engine PUBLIC
    GLFW_INCLUDE_NONE
)

# Shipping builds compile the developer tools out (khy/DevTools.h).
if(KHY_SHIPPING)
    target_compile_definitions(khy_engine PUBLIC KHY_DEV_TOOLS=0)
else()
    target_compile_definitions(khy_engine PUBLIC KHY_DEV_TOOLS=1)
endif()

if(KHY_ENABLE_VALIDATION)
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_VALIDATION=1)
else()
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_VALIDATION=0)
endif()

# Physics backends by name, and RigidWorld forwarding to the one it was made with (khy/PhysicsBackend.h)
target_sources(khy_engine PRIVATE src/backends/PhysicsBackends.cpp)
set_source_files_properties(src/backends/PhysicsBackends.cpp PROPERTIES COMPILE_DEFINITIONS "KHY_PHYSICS_DEFAULT=\"${KHY_PHYSICS_BACKEND}\"")
set_source_files_properties(src/backends/AudioBackends.cpp PROPERTIES COMPILE_DEFINITIONS "KHY_AUDIO_DEFAULT=\"${KHY_AUDIO_BACKEND}\"")
if(KHY_ENABLE_JOLT)
    target_sources(khy_engine PRIVATE src/backends/jolt/JoltWorld.cpp src/backends/jolt/JoltLayerFilter.cpp src/backends/jolt/JoltDistanceMap.cpp src/backends/jolt/JoltProfile.cpp src/DistanceMap.cpp src/CarryFit.cpp src/BodyProxies.cpp src/BonePieces.cpp src/BodyContact.cpp src/RigidBreakables.cpp src/RigidBreakablesFracture.cpp src/RigidBreakablesSnapshot.cpp src/BreakableBake.cpp src/ScriptBreakablesBake.cpp src/ScriptBreakablesPieces.cpp src/MeltPieces.cpp src/Projectiles.cpp src/StuckRounds.cpp src/ShotTrails.cpp src/ScriptBreakables.cpp src/ScriptBullets.cpp src/Fasteners.cpp src/ScriptFasteners.cpp src/JointLibrary.cpp src/JoinTouching.cpp src/ScriptJoints.cpp src/BulletDamage.cpp src/backends/jolt/JoltCloth.cpp src/Cloth.cpp src/Garment.cpp src/Hair.cpp src/Locomotion.cpp src/SceneLoader.cpp src/modules/RigidBodyModule.cpp src/modules/PhysicsBridgeModule.cpp src/WaterBodyLink.cpp src/Felling.cpp src/FellingWorld.cpp src/ScriptFelling.cpp src/VehicleWreck.cpp
        src/net/WorldMoveCheck.cpp src/net/LevelSight.cpp src/net/LocomotionReplay.cpp)
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_JOLT=1)
    target_link_libraries(khy_engine PUBLIC Jolt)
else()
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_JOLT=0)
endif()

if(KHY_ENABLE_NET AND EMSCRIPTEN)
    # A browser has no UDP: online play there is the WebSocket transport
    # only, joining hosts and servers that listen for browsers (docs/WEB.md
    # "Online play"). No ENet, LAN search or servers; server lists and join
    # codes come over WebSocket, and voice chat takes the browser's microphone.
    target_sources(khy_engine PRIVATE src/net/WebSocketTransport.cpp src/net/RollbackOnlineWeb.cpp src/server/DirectoryWeb.cpp)
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_NET=1 KHY_NET_UDP=0)
    target_link_options(khy_engine PUBLIC -lwebsocket.js) # emscripten/websocket.h
    if(KHY_ENABLE_JOLT)
        target_sources(khy_engine PRIVATE src/modules/NetModule.cpp)
    endif()
    if(KHY_ENABLE_VOICE)
        target_sources(khy_engine PRIVATE src/voice/VoiceCodec.cpp src/voice/VoiceCleaner.cpp src/modules/WebMicInput.cpp)
        target_link_libraries(khy_engine PUBLIC opus PRIVATE khy_rnnoise khy_speexdsp)
        target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_VOICE=1)
        if(KHY_ENABLE_JOLT)
            target_sources(khy_engine PRIVATE src/modules/VoiceModule.cpp src/modules/VoiceHudModule.cpp)
        endif()
    else()
        target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_VOICE=0)
    endif()
elseif(KHY_ENABLE_NET)
    target_sources(khy_engine PRIVATE src/net/WebSocketTransport.cpp src/backends/enet/EnetTransport.cpp src/net/LocalNetworks.cpp src/backends/enet/DirectoryNet.cpp src/server/DirectoryWeb.cpp
        src/server/DedicatedServer.cpp src/server/RelayService.cpp src/server/Matchmaker.cpp src/net/RollbackOnline.cpp)
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_NET=1 KHY_NET_UDP=1)
    target_link_libraries(khy_engine PUBLIC khy_enet)
    if(WIN32)
        target_link_libraries(khy_engine PRIVATE iphlpapi) # GetAdaptersAddresses: the networks a search asks
    endif()
    if(KHY_ENABLE_JOLT)
        target_sources(khy_engine PRIVATE src/modules/NetModule.cpp)
    endif()
    if(KHY_ENABLE_VOICE)
        target_sources(khy_engine PRIVATE src/voice/VoiceCodec.cpp src/voice/VoiceCleaner.cpp)
        target_link_libraries(khy_engine PUBLIC opus PRIVATE khy_rnnoise khy_speexdsp)
        target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_VOICE=1)
        if(KHY_ENABLE_JOLT)
            target_sources(khy_engine PRIVATE src/modules/VoiceModule.cpp src/modules/VoiceHudModule.cpp)
        endif()
    else()
        target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_VOICE=0)
    endif()
else()
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_NET=0 KHY_NET_UDP=0)
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_VOICE=0)
endif()

if(KHY_ENABLE_VALKEY)
    target_sources(khy_engine PRIVATE src/storage/ValkeyStore.cpp)
    target_link_libraries(khy_engine PUBLIC khy_hiredis)
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_VALKEY=1)
else()
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_VALKEY=0)
endif()
if(KHY_ENABLE_POSTGRES)
    target_sources(khy_engine PRIVATE src/storage/PostgresStore.cpp)
    target_link_libraries(khy_engine PUBLIC PostgreSQL::PostgreSQL)
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_POSTGRES=1)
else()
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_POSTGRES=0)
endif()
# OpenXR headsets (ENG-F20, khy/Xr.h): without it XrSession says "no OpenXR in this build".
if(KHY_ENABLE_XR)
    target_link_libraries(khy_engine PRIVATE khy_openxr_loader)
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_XR=1)
else()
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_XR=0)
endif()

if(KHY_ENABLE_STEAM_AUDIO)
    target_sources(khy_engine PRIVATE src/SteamAudioSpatializer.cpp)
    target_link_libraries(khy_engine PUBLIC khy_steamaudio)
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_STEAM_AUDIO=1)
else()
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_STEAM_AUDIO=0)
endif()

if(ENGINE_ENABLE_LUA)
    target_sources(khy_engine PRIVATE src/ScriptVM.cpp src/LuaAux.cpp src/ScriptBehavior.cpp src/ScriptStateMachine.cpp src/ScriptTimeline.cpp src/ScriptZones.cpp src/ScriptWires.cpp src/ScriptLevel.cpp src/ScriptParts.cpp src/ScriptMusic.cpp src/ScriptWorld.cpp src/ScriptWeather.cpp src/ScriptWfc.cpp src/ScriptGen.cpp src/RoomFit.cpp src/WalkReach.cpp src/SpawnGuard.cpp src/HouseKit.cpp src/HouseStatic.cpp src/StreetPlan.cpp src/Dormancy.cpp src/ScriptDormancy.cpp src/HouseKitLua.cpp src/ScriptSpline.cpp src/VehicleRig.cpp src/ScriptDep.cpp src/ScriptGameData.cpp src/ScriptHearing.cpp src/ScriptCombat.cpp src/ScriptRagdoll.cpp src/ScriptVoxels.cpp src/ScriptWater.cpp src/ScriptSight.cpp src/ScriptSurf.cpp src/ScriptCalls.cpp src/ScriptTables.cpp src/ScriptStore.cpp src/ScriptBodySpawn.cpp src/modules/ScriptModule.cpp src/modules/ScriptAnim.cpp src/modules/ScriptBindings.cpp src/modules/ScriptPrefabs.cpp src/modules/ScriptEditorScenes.cpp src/modules/ScriptPrefabBodies.cpp src/modules/ScriptInteractions.cpp src/modules/ScriptSlots.cpp src/modules/ScriptVehicles.cpp src/modules/VehicleRider.cpp src/modules/ScriptSurfaces.cpp src/modules/ScriptFxLooks.cpp src/modules/ScriptIds.cpp src/modules/ScriptGraphs.cpp src/modules/ScriptPlay.cpp src/modules/ScriptGenPlace.cpp src/modules/ScriptCamera.cpp src/modules/ScriptImpact.cpp src/modules/ScriptNesting.cpp src/modules/ScriptProfile.cpp src/modules/ScriptLocale.cpp src/modules/ScriptSettings.cpp src/modules/ScriptReplication.cpp)
    if(KHY_ENABLE_NET AND NOT EMSCRIPTEN)
        target_sources(khy_engine PRIVATE src/server/ServerScripts.cpp)
    endif()
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_LUA=1)
    target_link_libraries(khy_engine PUBLIC lua_lib)
    # The Lua script checker (khy/LuaCheck.h, docs/LUA_CHECK.md): luacheck
    # (MIT, third_party/luacheck), the engine's own rules and the API index are
    # built into the engine, so the editor and tools/lua_check need no files.
    file(GLOB_RECURSE _khy_luacheck_files CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/third_party/luacheck/luacheck/*.lua)
    set(_khy_luacheck_embed "khy_check=${CMAKE_CURRENT_SOURCE_DIR}/src/lua_check/khy_check.lua"
                            "api.json=${CMAKE_SOURCE_DIR}/engine/api/khy_lua_api.json"
                            "examples.json=${CMAKE_SOURCE_DIR}/engine/api/khy_examples.json")
    foreach(_f ${_khy_luacheck_files})
        file(RELATIVE_PATH _rel ${CMAKE_SOURCE_DIR}/third_party/luacheck ${_f})
        string(REGEX REPLACE "\\.lua$" "" _mod "${_rel}")
        string(REGEX REPLACE "/init$" "" _mod "${_mod}")
        string(REPLACE "/" "." _mod "${_mod}")
        list(APPEND _khy_luacheck_embed "${_mod}=${_f}")
    endforeach()
    string(REPLACE ";" "|" _khy_luacheck_embed "${_khy_luacheck_embed}") # a ; would split the command line
    set(_khy_luacheck_cpp ${CMAKE_CURRENT_BINARY_DIR}/generated/LuaCheckFiles.cpp)
    add_custom_command(OUTPUT ${_khy_luacheck_cpp}
        COMMAND ${CMAKE_COMMAND} -DOUT=${_khy_luacheck_cpp} -DNAMESPACE=khy -DTABLE=kLuaCheckFiles
                "-DFILES=${_khy_luacheck_embed}" -P ${CMAKE_SOURCE_DIR}/build-setup/cmake/embed_files.cmake
        DEPENDS ${_khy_luacheck_files} ${CMAKE_CURRENT_SOURCE_DIR}/src/lua_check/khy_check.lua
                ${CMAKE_SOURCE_DIR}/engine/api/khy_lua_api.json ${CMAKE_SOURCE_DIR}/engine/api/khy_examples.json ${CMAKE_SOURCE_DIR}/build-setup/cmake/embed_files.cmake
        COMMENT "Embedding the Lua checker" VERBATIM)
    target_sources(khy_engine PRIVATE src/LuaCheck.cpp ${_khy_luacheck_cpp})
else()
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_LUA=0)
endif()

if(KHY_ENABLE_TRACY)
    target_link_libraries(khy_engine PUBLIC khy_tracy) # build-setup/cmake/tracy.cmake
    target_compile_definitions(khy_engine PUBLIC KHY_HAS_TRACY=1)
else()
    target_compile_definitions(khy_engine PUBLIC KHY_HAS_TRACY=0)
endif()

if(KHY_ENABLE_GPU_PROFILER)
    # The option compiles against VulkanProfiler's extension header, which
    # only a separate VulkanProfiler install provides (docs/BUILDING.md
    # section 4). Say so at configure time instead of failing every
    # Vulkan source file with "VkProfilerEXT.h: No such file".
    find_path(KHY_VK_PROFILER_INCLUDE_DIR VkProfilerEXT.h
        PATH_SUFFIXES include include/vulkan VkLayer_profiler_layer)
    if(NOT KHY_VK_PROFILER_INCLUDE_DIR)
        message(FATAL_ERROR "KHY_ENABLE_GPU_PROFILER is ON (the 'everything' presets) but VkProfilerEXT.h was not found. "
            "Install VulkanProfiler (docs/BUILDING.md, section 4), set KHY_VK_PROFILER_INCLUDE_DIR to its include folder, "
            "or configure with -DKHY_ENABLE_GPU_PROFILER=OFF.")
    endif()
    target_include_directories(khy_engine PUBLIC ${KHY_VK_PROFILER_INCLUDE_DIR})
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_GPU_PROFILER=1)
else()
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_GPU_PROFILER=0)
endif()

if(KHY_ENABLE_FEMFX)
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_FEMFX=1)
    target_link_libraries(khy_engine PUBLIC femfx)
    # MUST match third_party/FEMFX/CMakeLists.txt's own compile options
    # exactly. FEMFX's headers are full of `inline` functions using
    # AVX2/FMA SIMD intrinsics directly (FmInitVector3, FmInitMatrix3,
    # etc.) — any translation unit that includes AMD_FEMFX.h and calls
    # them, like PhysicsModule.cpp, inlines and compiles that SIMD code
    # itself. Compiling it with different -m flags than the femfx
    # library itself was built with is a real, reproduced ABI mismatch
    # across the vector-register calling convention — found as an
    # actual segfault (that a stack-lifetime fix did NOT resolve,
    # ruling that theory out first) before landing on this as the
    # actual cause, not assumed.
    target_compile_options(khy_engine PUBLIC ${KHY_FEMFX_SIMD_FLAGS})
else()
    target_compile_definitions(khy_engine PUBLIC KHY_ENABLE_FEMFX=0)
endif()

if(TARGET khy_accesskit)
    target_link_libraries(khy_engine PRIVATE khy_accesskit)
endif()
if(WIN32)
    target_link_libraries(khy_engine PRIVATE ole32) # SAPI speech (Accessibility::systemSpeech)
endif()

if(WIN32)
    target_compile_definitions(khy_engine PUBLIC KHY_PLATFORM_WINDOWS=1)
elseif(ANDROID)
    target_compile_definitions(khy_engine PUBLIC KHY_PLATFORM_ANDROID=1)
elseif(IOS)
    target_compile_definitions(khy_engine PUBLIC KHY_PLATFORM_IOS=1)
elseif(APPLE)
    target_compile_definitions(khy_engine PUBLIC KHY_PLATFORM_MACOS=1)
else()
    target_compile_definitions(khy_engine PUBLIC KHY_PLATFORM_LINUX=1)
endif()

# Recorded in benchmark reports (khy/BenchmarkReport.h) so results from
# Debug and Release builds are never confused with each other.
target_compile_definitions(khy_engine PRIVATE KHY_BUILD_TYPE="${CMAKE_BUILD_TYPE}")
# ...and which code: the release name (the Release workflow passes the tag); the commit is below (khy_build_commit).
# A name counts for the configure it is given to only (G852: the Android tree was configured once with
# -DKHY_VERSION_NAME=proof-9f0c6592f and, cached, every later build of newer code reported that name). Given again
# with every configure that wants it (the Release workflow does); otherwise "dev", and the commit says the rest.
set(_khy_version_name "dev")
if(DEFINED CACHE{KHY_VERSION_NAME})
    # Left in the cache by the CMakeLists before G852 (it carries that help text), the stale name is dropped too;
    # from this configure's command line (-D) it counts.
    get_property(_khy_version_help CACHE KHY_VERSION_NAME PROPERTY HELPSTRING)
    if(NOT "${_khy_version_help}" MATCHES "^Version name written into benchmark reports" AND NOT "${KHY_VERSION_NAME}" STREQUAL "")
        set(_khy_version_name "${KHY_VERSION_NAME}")
    endif()
endif()
unset(KHY_VERSION_NAME CACHE)
unset(KHY_VERSION_NAME)
# Only the files that use the name get it: on the whole target, a change rebuilt all of khy_engine for a string.
set_source_files_properties(src/modules/EditorShellUi.cpp src/backends/sdl/SystemInfo.cpp PROPERTIES
                            COMPILE_DEFINITIONS "KHY_VERSION_NAME=\"${_khy_version_name}\"")
# G650: the commit actually built (khy/BuildCommit.h), written at every build, not only when the tree was configured
# (it was, and a tree configured at an older commit kept naming it after newer code was built). Only BuildCommit.cpp
# includes it, so a new commit rebuilds one file.
set(_khy_commit_header ${CMAKE_CURRENT_BINARY_DIR}/generated/commit/BuildCommitValue.h)
add_custom_target(khy_build_commit
                  COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_SOURCE_DIR} -DOUT=${_khy_commit_header} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/BuildCommit.cmake
                  BYPRODUCTS ${_khy_commit_header}
                  COMMENT "build commit"
                  VERBATIM)
add_dependencies(khy_engine khy_build_commit)
target_sources(khy_engine PRIVATE src/BuildCommit.cpp)
set_source_files_properties(src/BuildCommit.cpp PROPERTIES INCLUDE_DIRECTORIES ${CMAKE_CURRENT_BINARY_DIR}/generated/commit)

# The key cooked art is encrypted with (khy/CookedFile.h, docs/COOKED_ART.md).
# Two git-ignored files, so the public repository never holds either and
# every build from one checkout (Linux, the Windows cross build in Docker)
# agrees on them:
#   .khy-art.key    the checkout's master secret (64 hex digits), made once
#   .khy-art.build  this bake's id (32 hex digits); bake_with_art.sh writes
#                   a new one for every bake, so each download has its own key
# Missing: made here. bake_with_art.sh makes both from the OS's secure
# random source first; CMake's RANDOM is weaker.
# The build's key is SHA3-256 over both, worked out here, so the master
# secret never reaches a binary; the binary holds the key XOR a mask (also
# derived here) and joins them only while decrypting (CookedFile.cpp).
set(KHY_ART_KEY_FILE "${CMAKE_SOURCE_DIR}/.khy-art.key" CACHE FILEPATH "Master key file for cooked art (64 hex digits); made on first configure when missing")
set(KHY_ART_BUILD_FILE "${CMAKE_SOURCE_DIR}/.khy-art.build" CACHE FILEPATH "Cooked-art build id file (32 hex digits); made on first configure when missing, new per bake")
function(khy_read_hex_file file digits out)
    if(NOT EXISTS "${file}")
        string(RANDOM LENGTH ${digits} ALPHABET "0123456789abcdef" _hex)
        file(WRITE "${file}" "${_hex}\n")
        message(STATUS "Cooked art: made ${file}")
    endif()
    file(READ "${file}" _hex)
    string(STRIP "${_hex}" _hex)
    string(TOLOWER "${_hex}" _hex)
    string(LENGTH "${_hex}" _len)
    if(NOT _hex MATCHES "^[0-9a-f]+$" OR NOT _len EQUAL ${digits})
        message(FATAL_ERROR "${file} must hold ${digits} hex digits")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
    set(${out} "${_hex}" PARENT_SCOPE)
endfunction()
khy_read_hex_file("${KHY_ART_KEY_FILE}" 64 _khy_art_master)
khy_read_hex_file("${KHY_ART_BUILD_FILE}" 32 _khy_art_build)
string(SHA3_256 _khy_art_key "khy-art-key/2\n${_khy_art_master}\n${_khy_art_build}")
string(SHA3_256 _khy_art_mask "khy-art-mask/2\n${_khy_art_master}\n${_khy_art_build}")
string(SHA3_256 _khy_art_tag "khy-art-tag/2\n${_khy_art_build}")
set(_khy_art_masked "")
set(_khy_art_mask_bytes "")
foreach(_i RANGE 0 31)
    math(EXPR _at "${_i} * 2")
    string(SUBSTRING "${_khy_art_key}" ${_at} 2 _k)
    string(SUBSTRING "${_khy_art_mask}" ${_at} 2 _m)
    math(EXPR _x "0x${_k} ^ 0x${_m}" OUTPUT_FORMAT HEXADECIMAL)
    string(APPEND _khy_art_masked "${_x},")
    string(APPEND _khy_art_mask_bytes "0x${_m},")
endforeach()
string(SUBSTRING "${_khy_art_tag}" 0 16 _khy_art_tag)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _khy_art_tag_bytes "${_khy_art_tag}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/khy_art_key.h"
     CONTENT "// Generated from KHY_ART_KEY_FILE and KHY_ART_BUILD_FILE (engine/CMakeLists.txt); never commit.\n#pragma once\nstatic const unsigned char kArtKeyMasked[32] = { @_khy_art_masked@ };\nstatic const unsigned char kArtKeyMask[32] = { @_khy_art_mask_bytes@ };\nstatic const unsigned char kArtBuildTag[8] = { @_khy_art_tag_bytes@ };\n" @ONLY)
# Which bake these programs read cooked art of (not secret: every cooked file starts with it). export_game.py checks
# that the cooker it seals an export with is of the same bake.
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/bin/art-build.tag" CONTENT "@_khy_art_tag@\n" @ONLY)
set_source_files_properties(src/CookedFile.cpp PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_CURRENT_BINARY_DIR}/generated")

# The hardware target a build starts on when KHY_TARGET isn't set
# (khy/HardwareTarget.h). Empty = detect the device. The hardware presets
# in CMakePresets.json set it (steam-deck, handheld-pc, desktop-low).
set(KHY_DEFAULT_TARGET "" CACHE STRING "Hardware target this build defaults to (steam-deck, handheld-pc, desktop-low, android, ios, desktop); empty = detect. docs/PLATFORMS.md")
target_compile_definitions(khy_engine PRIVATE KHY_DEFAULT_TARGET="${KHY_DEFAULT_TARGET}")
if(KHY_PLATFORM_BACKEND_LIBRARIES)
    target_link_libraries(khy_engine PUBLIC ${KHY_PLATFORM_BACKEND_LIBRARIES})
endif()

# selectLodExact must round exactly as engine/shaders/gpu_cull.comp does (GPU
# culling pictures match the CPU path's): no fused multiply-adds there,
# which -mfma (KHY_FEMFX_SIMD_FLAGS) would otherwise allow. khy/LodChain.h.
if(MSVC)
    set_source_files_properties(src/LodChain.cpp PROPERTIES COMPILE_OPTIONS "/fp:precise")
else()
    set_source_files_properties(src/LodChain.cpp PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
endif()

# Hot CPU loops stay optimized in Debug builds too (same reasoning as
# FEMFX, docs/BUGS.md BUG-029): texture mip generation, voxelization and
# fracture setup are pure number crunching, 5-20x slower at -O0, and
# nobody steps through them in a debugger. docs/OPTIMIZATION.md log #15.
if(NOT MSVC)
    set_source_files_properties(src/Sky.cpp src/CloudNoise.cpp src/EnvMap.cpp src/Texture.cpp src/TexturePrefetch.cpp src/TextureStyle.cpp src/TextureMips.cpp src/TextureCache.cpp src/ModelCache.cpp src/TextureCompress.cpp src/VoxelTets.cpp src/ShellTets.cpp src/InteriorColor.cpp src/FracturePattern.cpp src/VoronoiFracture.cpp src/ParticleFluid.cpp src/TaskPool.cpp src/MpmWater.cpp src/MeltVolume.cpp src/JigglePhysics.cpp src/JiggleTissue.cpp src/AutoRig.cpp src/Ocean.cpp src/FloatingBodies.cpp src/backends/jolt/JoltCloth.cpp
        PROPERTIES COMPILE_OPTIONS "$<$<NOT:$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>>:-O2>")
endif()

# KHY_CLOTH_STRICT_FP=ON: the cloth pass without fused multiply-adds, so
# two builds of it that do the same arithmetic give the same cloth bit for
# bit (cloth_demo's KHY_CLOTH_CHECKSUM, docs/CLOTH.md "Where the time
# goes"). Only for checking a speed-up; off, the compiler fuses as it likes.
option(KHY_CLOTH_STRICT_FP "Compile the cloth pass with -ffp-contract=off, to compare two builds bit for bit (docs/CLOTH.md)" OFF)
if(KHY_CLOTH_STRICT_FP AND NOT MSVC)
    set_property(SOURCE src/backends/jolt/JoltCloth.cpp APPEND PROPERTY COMPILE_OPTIONS "-ffp-contract=off")
endif()
# Jolt is built without RTTI: a class derived from one of its classes must be too (JoltLayerFilter.h).
if(MSVC)
    set_property(SOURCE src/backends/jolt/JoltLayerFilter.cpp src/backends/jolt/JoltDistanceMap.cpp APPEND PROPERTY COMPILE_OPTIONS "/GR-")
else()
    set_property(SOURCE src/backends/jolt/JoltLayerFilter.cpp src/backends/jolt/JoltDistanceMap.cpp APPEND PROPERTY COMPILE_OPTIONS "-fno-rtti")
endif()

# ---------------------------------------------------------------------------
# The start-up CPU check (task 107, khy/CpuCheck.h, docs/PLATFORMS.md "CPUs
# without AVX2"). Our normal builds need AVX2: Jolt's USE_* options are PUBLIC,
# so -mavx2 -mfma reach every file that uses khy_engine. On an older CPU the
# program would stop at its first AVX2 instruction with "illegal instruction".
# Two tiny object libraries, linked into every program that links khy_engine:
#  - khy_cpu_built: one constant saying what the engine was compiled for. It
#    gets khy_engine's usage flags (so Jolt's, FEMFX's and a preset's -march),
#    and holds data only.
#  - khy_cpu_check: the check itself, built for baseline x86-64 (SSE2) whatever
#    the preset says, and without LTO, so the code stays as built. It runs
#    first (Linux: .preinit_array, before even the shared libraries' start-up
#    code; elsewhere a priority-101 constructor) and prints a plain message.
# Objects, not part of the static library: a member nothing calls would be
# left out of the link.
# ---------------------------------------------------------------------------
add_library(khy_cpu_built OBJECT src/cpu/CpuBuiltFeatures.cpp)
target_include_directories(khy_cpu_built PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(khy_cpu_built PRIVATE $<TARGET_PROPERTY:khy_engine,INTERFACE_COMPILE_OPTIONS>)
if(TARGET Jolt)
    target_compile_options(khy_cpu_built PRIVATE $<TARGET_PROPERTY:Jolt,INTERFACE_COMPILE_OPTIONS>)
endif()
add_library(khy_cpu_check OBJECT src/cpu/CpuCheck.cpp)
target_include_directories(khy_cpu_check PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
set_target_properties(khy_cpu_check PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$" AND NOT EMSCRIPTEN AND NOT MSVC)
    # After the preset's -march, so this one wins.
    target_compile_options(khy_cpu_check PRIVATE -march=x86-64 -mtune=generic -fno-lto)
endif()
# Executables only: the Linux check sits in .preinit_array, which a shared
# library may not have (and a library is always loaded by some program that
# has the check already).
target_link_libraries(khy_engine INTERFACE
    "$<$<STREQUAL:$<TARGET_PROPERTY:TYPE>,EXECUTABLE>:$<TARGET_OBJECTS:khy_cpu_check>;$<TARGET_OBJECTS:khy_cpu_built>>")

# Task 110: generated sources (tables of embedded files with a struct of the same name, icons) stay out of the unity units.
if(KHY_UNITY_BUILD)
    get_target_property(_khy_unity_sources khy_engine SOURCES)
    foreach(_src IN LISTS _khy_unity_sources)
        if(_src MATCHES "/generated/")
            set_source_files_properties(${_src} PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
        endif()
    endforeach()
endif()
