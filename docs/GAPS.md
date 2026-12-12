# قائمة النواقص الفعلية

> جرد T-002، أُنشئ في 2026-12-12 من الشيفرة والاختبارات لا من أوصاف
> README. المستويات من الدستور: 1 موجود، 2 مختبَر وحدوياً، 3 يعمل في مشهد
> Vulkan فعلي، 4 مُجرَّب على الهاتف، 5 محقِّق للأداء. لا يعني بناء APK بلوغا
> المستوى 3.

## نطاق الجرد وخط الأساس

- الشيفرة المفحوصة: فرع `arena/f02587e1-enginepreview` بعد استلام T-002.
- اختبار المضيف الرسمي في `.github/workflows/android.yml` نُفّذ محلياً
  بـ`-std=c++20 -Wall -Wextra -Wpedantic -Werror -pthread` ونجح.
- آخر بناء `main` موثّق: Actions run `48894313146`، ناجح،
  `frontline-command-release-apk-47`.
- لا يوجد `logcat` أو صور أو قياس من Note 20 Ultra. لذلك **أعلى مستوى مثبت
  لأي نظام رسومي هو 1 أو 2، وليس 3/4/5**.
- النتيجة لا تعني أن الكود لا يعمل على الهاتف؛ تعني أن الدليل غير متوفر.

## مصفوفة الأنظمة

| النظام | الكود والدليل | المستوى المثبت | النقص الفعلي | المهمة/التبعية | الأولوية والجهاز/القرار |
|---|---|---|---|---|---|
| Math / Transform / SceneGraph / SceneManager | `Engine/Core/Math`، `Transform`، `Engine/Scene`؛ اختبارات في `main()` و`TestCameraProjectionAndMultipleCameras` | 2 | لا اختبارات fuzz/حدود شاملة للـhierarchy، ولا قياس تخصيصات | T-006/T-007 | P1؛ مضيف |
| Engine / Application / Time / Input / Logger | `Engine/Core` و`Core/Log`؛ تُهيّأ ضمن `TestWarGamePresentation` | 1–2 | تهيئة Engine مغطاة جزئياً؛ لا اختبارات مستقلة كافية للوقت والإدخال ودورة الحياة | T-007 | P0؛ مضيف ثم جهاز |
| Camera وTouch Navigation | `Camera.*`، `CameraTouchController.*`؛ `TestCameraProjectionAndMultipleCameras`، `TestTouchCameraController` | 2 | منطق الإيماءات مغطى، لكن اللمس الفعلي وDPI والاتجاهات غير متحقق منها | T-007/T-011 | P0؛ جهاز مطلوب للمستوى 4 |
| Mesh / Primitive / Material / Texture2D | `Engine/Geometry`؛ `TestGeometry`، `TestPbrLightingAndResources` | 2 | البيانات RGBA8 فقط؛ لا loader خارجي ولا اختبار تسرب/ذاكرة GPU | T-014/T-030 | P1؛ D-004 لـglTF |
| Planet Surface والإحداثيات | `PlanetSurface.*`؛ `TestPlanetGeometryAndCoordinates` | 2 | مجسم كروي procedural؛ ليس كوكباً واسعاً أو بيانات ارتفاع حقيقية | T-029 | P2؛ جهاز وأداء ومصدر بيانات |
| Terrain وLOD محلي | `Terrain.*`؛ `TestTerrainHeightmapsAndLod` يختبر 3 مستويات والالتحام | 2 | لا streaming فعلي للبلاطات ولا تحميل/تحرير حسب الكاميرا؛ لا بيانات حقيقية | T-015/T-029 | P1؛ جهاز وقياس ذاكرة |
| PBR وSceneLighting على CPU | `Pbr.*`، `SceneLighting.*`؛ `TestPbrLightingAndResources` | 2 | مرجع CPU محدود؛ لا فحص بصري لمطابقة shader مع المرجع | T-018/T-019 | P1؛ جهاز |
| Vulkan Renderer وSwapchain والموارد | `Engine/Render/Vulkan/` مقسم إلى ستة ملفات تنفيذية، أكبرها `VulkanParticleResources.cpp` ‏817 سطراً؛ يبنى في CI | 1 | لا اختبار تنفيذي على المضيف ولا جهاز؛ التقسيم M-04 يعالج الحجم فقط ولا يرفع مستوى التحقق | T-001 | P0؛ جهاز |
| Render scene/frustum culling | `scene.Graph().Traverse` يرسم الكائنات النشطة؛ لا Frustum في الشيفرة؛ `VK_CULL_MODE_NONE` | 1 | لا استبعاد خارج منظور الكاميرا ولا عدّ Draw Calls ولا back-face culling | T-012 | P0؛ جهاز وقياس قبل/بعد |
| General instancing / batching | الجسيمات تستخدم instanced/indirect draws؛ المجسمات العامة `vkCmdDrawIndexed` لكل كائن | 1 | لا instancing للوحدات/الأشجار/المباني ولا batching عام | T-013 | P1؛ جهاز وقياس Draw Calls |
| Shadow map | خريطة directional واحدة 512 مع PCF | 1 | لا Cascaded Shadow Maps ولا تغطية قريبة/بعيدة متحقق منها | T-017 | P2؛ جهاز وقياس GPU |
| Environment/IBL | `environmentMap` و`imageBasedLightingStrength` وعينة equirectangular و`roughReflection` | 1 | لا prefiltered mip chain ولا irradiance ولا BRDF LUT؛ العينة غير مفلترة | T-018 | P2؛ جهاز |
| Tone mapping / exposure | CPU `ToneMapReinhardGamma` مختبَر؛ shader يستخدم Reinhard وgamma شرطياً | 1 للـGPU، 2 للمرجع | لا exposure control أو color grading أو مسار لون موثق عبر swapchain formats | T-019 | P2؛ جهاز |
| VFX CPU | pool وpresets وsequences وattachment وLOD/far culling؛ `TestParticleSystemAndVfx` | 2 | لا تحقق بصري أو أداء GPU؛ نتيجة 0.181ms/frame للمضيف فقط | T-011/T-022 | P1؛ جهاز للأداء |
| VFX GPU compute | `particle.comp` ومسارات GPU في `VfxManager`/`VulkanRenderer`؛ بيانات GPU-facing مختبرة | 1 | لا تنفيذ compute فعلي مثبت على Vulkan أو مقارنة CPU/GPU | T-001/T-011 | P0؛ جهاز |
| Vehicles وعجلاتها وجنازيرها | `Engine/Vehicle`؛ `TestVehicleSubsystem` يشمل الحركة والفرامل والكتلة والتروس والكاميرا واللمس | 2 | حركة kinematic وليست rigid-body physics؛ نموذجان procedural فقط | T-031 | P1؛ مضيف ثم جهاز |
| Vehicle LOD | `ProceduralLowPoly/HighDetail` واختيار حسب المسافة في `AndroidApp` | 1–2 للنموذج، 1 للاختيار | لا نظام LOD عاماً ولا hysteresis/قياس انتقال؛ الوحدات والمباني غير مشمولة | T-016 | P1؛ جهاز وقياس |
| TacticsGame | `samples/frontline_command/TacticsGame.*`؛ 6 مهمات وحتمية وفوز واختبارات أوامر/تعزيزات | 2 | موجود في عينة Frontline Command خارج النواة بعد M-01؛ لا اختبار sanitizers ضمن CI | T-006 | P0؛ مضيف/CI |
| WarGame presentation/HUD/persistence | `samples/frontline_command/android/WarGame.*`؛ `TestWarGamePresentation` | 2 للمنطق | واجهة وHUD فعليان غير مثبتين على شاشة؛ لا اختبار لمس متعدد حقيقي أو استعادة lifecycle | T-007/T-001 | P0؛ جهاز |
| Android lifecycle/input/storage | وحدات `Platform/Android/native/*` و`main.cpp`؛ تُبنى NDK | 1 | لا اختبارات Android instrument/host؛ pause/resume/low-memory غير متحقق منها | T-007 | P0؛ جهاز |
| Fallback Screen | `FallbackScreen.*` | 1 | لا دليل على تفعيله أو وضوحه عند فشل Vulkan | T-001 | P0؛ جهاز |
| Audio game bridge | `GameAudio.*` يستخدم Android `SoundPool` | 1 | لا `Audio/` عاماً ولا AAudio/OpenSL ولا spatial audio؛ host path لا يثبت الصوت | T-027/T-028، D-003 | P2؛ قرار ثم جهاز |
| Shader build | CMake يستدعي glslc من NDK ويولّد SPIR-V في شجرة البناء؛ `tools/compile_shaders.py` و`tests/test_shaders.py` يفحصان hashes المصادر والمتون | 2 للبناء والفحص | لا تنفيذ GPU/بصري على جهاز؛ اختلاف موجّه الشيدر لا يُختبر إلا في بناء Android | M-05؛ T-001 | P0؛ جهاز |
| Performance instrumentation | GPU timestamps و`estimatedGpuMemoryBytes` وengine delta وDraw Calls وعدّادات VFX وlog/HUD و`AndroidDiagnostics` | 1 | العدّ والملف منجّزان برمجيًا في T-011؛ لا actual/allocator budget ولا `docs/perf` ولا قياس جهاز بعد | T-001/T-011 | P0؛ جهاز لرفع المستوى |
| Physics / collision / raycast | لا مجلد `Physics` ولا AABB/Sphere/Ray/rigid-body API | 0 | النظام كله مطلوب؛ `ScreenToGround` خاص بالكاميرا وليس بديلاً | T-024/T-025/T-026 | P1؛ مضيف أولاً |
| Sky/day-night/weather/water rendering | لا أنظمة sky/sun/moon/weather؛ `Fog` preset جسيمات و`TerrainType::Water` وmaterial water في اللعبة | 0 للأنظمة المطلوبة | لا دورة نهار/ليل، سحب/ضباب مشهد، طقس، أمواج أو انعكاسات | T-020–T-023 | P2؛ جهاز وأداء |
| glTF import | لا مجلد/loader/glTF في الشيفرة | 0 | لا meshes/materials/animations خارجية | T-030، D-004 | P2؛ قرار ثم جهاز |
| Release/update pipeline | workflow يبني release APK ويرفع artifact | 1 للبناء | لا signing ثابت معتمد، `versionCode` release policy، أو Obtainium | T-004/T-005، D-002 | P0؛ موافقة ثم جهاز |
| Identity | الاسم المعروض RM، `librm.so`، namespace `dev.mimr5445.rm`، وartifact ‏`rm-release-apk-*`؛ يبنى في CI | 2 للبناء | `applicationId` المثبت ما زال `com.frontlinecommand.game` عمداً لأن D-002 لم يُحسم؛ لا دليل على ظهور الاسم على جهاز | M-07؛ T-004/D-002 | P0؛ قرار مالك للجهاز/الإصدار |
| Tests and CI | host test واحد شامل + Android release build | 2 للمنطق وCI_BUILT للبناء | لا ASan/UBSan في CI، لا Vulkan validation على جهاز، لا performance regression budgets | T-000/T-011 | P0؛ مضيف/جهاز |

## ترتيب المعالجة المعتمد

1. **P0 — سلامة الأساس:** أدلة T-001، حسم D-001، ثم إعادة الهيكلة
   T-006/T-007/T-008 وفصل Shader build T-009، مع T-011 قبل أي ادعاء أداء.
2. **P1 — قابلية القياس والتوسع:** T-012 وT-013 وT-015 وT-016، ثم الفيزياء
   T-024/T-025/T-026 واختبارات الجهاز المؤجلة.
3. **P2 — الصورة والمحتوى:** الإضاءة/البيئة T-017–T-023، الصوت T-027/T-028،
   العالم الحقيقي وglTF والمركبات الفيزيائية T-029–T-031 بعد القرارات.

لا يغيّر هذا الترتيب خارطة الدستور؛ بل يفسّر أولوية النواقص داخلها. لا يجوز
تجاوز المهام `BLOCKED` إلا بتفويض المالك الموثّق، ولا تُغلق مهام الجهاز
بالتنفيذ البرمجي وحده.

## قيود بيئة الوكيل

- لا JDK أو Android SDK/NDK محلي؛ تحقق APK يعتمد على GitHub Actions.
- لا هاتف أو محاكي؛ لا يمكن إنتاج `DEVICE_VERIFIED` أو `PERF_VERIFIED`.
- نتيجة VFX المحلية الجديدة: ذروة 1496 جسماً، و120 تحديثاً+بناء إطار
  استغرقت 21.682ms (0.181ms/إطار) على المضيف. **ليست قياس GPU/هاتف.**
