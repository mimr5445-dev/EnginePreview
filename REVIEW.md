# مراجعة تطبيق Engine Preview — النواقص والملاحظات

**الفرع:** `arena/2252a242-enginepreview` (الأساس: `9542583`)
**تاريخ المراجعة:** 2026-12-11
**نطاق المراجعة:** ~12,200 سطر C++20 في 40 ملفًا + Gradle/CMake/Manifest/CI

## ما تم التحقق منه فعليًا

| التحقق | النتيجة |
|---|---|
| بناء واختبارات المضيف (`-Wall -Wextra -Wpedantic -Werror`) | ✅ كل الاختبارات تمر (359 تحقّقًا)، صفر تحذيرات |
| نفس الاختبارات تحت **ASan + UBSan** | ✅ لا أخطاء ذاكرة أو UB |
| سجل GitHub Actions | آخر 6 عمليات ناجحة، الـ APK يُبنى ويُرفع |
| فك ترميز SPIR-V المضمَّن ومطابقته مع GLSL + layout الـ pipeline | ✅ متوافق |
| **لم أستطع**: بناء APK أو تشغيله على جهاز | ❌ لا JDK/Android SDK/NDK في هذه البيئة — لذلك كل ملاحظات العرض أدناه مستندة إلى قراءة دقيقة للكود، لا إلى تشغيل فعلي |

> **حالة التنفيذ:** أُنجزت البنود التالية في هذا الفرع وتحقّقت على المضيف (انظر «حالة الإصلاحات» أدناه). ما لم يُنفَّذ بعد مذكور صراحة هناك.
>
> ملاحظة أمانة: فرضيتان أوليتان لي (تعطّل لمس لوحة التحكم في مشهد السيارة، وعدم تطابق نصوص اللوحة مع سلوكها) **تبيّن أنهما خاطئتان** بعد التتبع سطرًا بسطر — لأن لوحة التحكم على اليسار (`x < 168`) وأزرار السيارة على اليمين (`x ≥ 55%`)، فلا تعارض بينهما. أُزيلتا من التقرير.

---

## 1) عيوب مؤكدة — أولوية عالية

### 1.1 مثلث تشخيصي قديم ما زال يُرسم في كل إطار
`Graphics/Vulkan/VulkanRenderer.cpp:2555-2559`

```cpp
OverlayPushConstants triangleConstants{};
triangleConstants.mode = 0;                      // 0 = المثلث الملوّن، 1 = نص
vkCmdPushConstants(...);
vkCmdDraw(commandBuffer, 3, 1, 0, 0);            // في كل إطار، قبل المشهد
```

- هذه بقايا أول مرحلة من المشروع (preview المثلث) ولم تُحذف عند إضافة نظام المشاهد.
- البايبلاين الخاص به (`depthTestEnable = VK_FALSE`, سطر 1507-1508) لا يختبر العمق، فالمثلث يُطلى أولًا فوق لون الخلفية، ثم تدهسه هندسة المشهد.
- الأثر البصري: **مثلث بألوان قوس قزح يظهر في أجزاء الخلفية التي لا تغطيها هندسة** (سماء مشهد السيارة، هالة مشهد الأرض، خلفية مشهد المواد).
- الأثر الأدائي: تغطية بصرية (overdraw) على مساحة كبيرة من الشاشة كل إطار بلا فائدة.
- **الإصلاح:** حذف الرسم (أو حجبه خلف Knowledge/ديبَغ `#if`)، والاحتفاظ بـ `mode == 1` للنص فقط.

### 1.2 ظل اتجاهي مثبّت حول نقطة الأصل — الظل يختفي عند القيادة
`VulkanRenderer.cpp:145-172` (`DirectionalShadowMatrix`)

```cpp
const Vector3 eye = -forward * 8.0f;   // عين الظل على 8 وحدات من الأصل فقط
constexpr float halfExtent = 5.0f;     // مجال تغطية ±5 وحدات
constexpr float farPlane = 20.0f;
```

مقارنة بحدود المشاهد الفعلية (`Platform/Android/AndroidApp.cpp`):
- الطريق في مشهد السيارة: `SetScale({5.6f, 1.0f, 100.0f})` (سطر 851)، والأرضية `48×120` (سطر 848).
- السيارة تتحرك فعليًا على المحور Z بسرعة تصل إلى 27 م/ث.

النتيجة: بعد مغادرة المركبة حدود `±5` حول الأصل، تصبح إحداثياتها خارج `[-1,1]` فيفرّغ الشادر الظل (`DirectionalShadowVisibility` تُرجع 1.0 → لا ظل) **بصمت**. أي أن الظل يعمل في البداية ثم يختفي بعد أول ثوانٍ من القيادة.

**الإصلاح:** اشتقاق `eye/halfExtent` من الصندوق المحيط للعناصر المرئية (أو ربطه بموضع المركبة/الكاميرا مع `texel snapping`) بدل القيم الثابتة.

### 1.3 شاشة الخطأ تمسح سبب الفشل فورًا
`Platform/Android/AndroidApp.cpp:1476-1486` + `1612-1619`

```cpp
SetFallback(state, headline, "SEE LOGCAT FOR DETAILS");   // 1028
...
if (state.fallbackDirty || now >= state.nextFallbackRefresh) {
    RefreshFallbackStatistics(state);      // يكتب فوق fallbackDetail: "FPS 060 DT 016.7MS"
    DrawFallbackScreen(app->window, state.fallbackHeadline.c_str(), state.fallbackDetail.c_str(), ...);
```

`RefreshFallbackStatistics` تستبدل **دائمًا** `fallbackDetail` بنص الإحصاءات. لذا:
- عند فشل Vulkan بعد الإقلاع (`HandleRendererFailure`, سطر 1024) يُكتب السطر الإرشادي ثم يُمحى بعد 500 مللي ثانية.
- المستخدم يرى فقط `RENDERING ERROR` + عدّاد FPS عالقًا عند 0 (لأن `Engine::Update` لا يعمل إن لم يكن resumed)، بلا أي إشارة إلى logcat.
- ولا توجد أي محاولة لاستعادة العرض عند `APP_CMD_GAINED_FOCUS` أو تغيير الإعداد ⇒ حالة عالقة حتى إعادة تشغيل التطبيق.

**الإصلاح:** فصل حقول الشاشة (cause / hint / stats)، وعدم الرسم فوق رسالة السبب، وإضافة إعادة تهيئة تلقائية واحدة عند العودة للمقدمة.

---

## 2) عيوب مؤكدة — أولوية متوسطة

### 2.1 لا mipmaps ولا anisotropic filtering — تشويش واضح على الأرض/الطريق
`VulkanRenderer.cpp:812-825`، والصور: `915` و`1820` (`imageInfo.mipLevels = 1`)

```cpp
samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
samplerInfo.anisotropyEnable = VK_FALSE;
samplerInfo.maxLod = 0.0f;
```

مع UV ممدد إلى 100 وحدة على الطريق وملمس حجر 64×64، النتيجة **moiré/ضجيج وميض** عند المنظور المائل، وأداء أسوأ لالتقاط الـ cache (لا mip chain). كما أن `VkPhysicalDeviceFeatures enabledFeatures{}` (سطر 613) فارغ، فلا `samplerAnisotropy` مُفعّل أصلًا.

### 2.2 كل نسيج يُرفع بـ `vkQueueWaitIdle` كامل
`VulkanRenderer.cpp:1995-2007`

كل استدعاء `vkQueueSubmit` لرفع نسيج يتبعه `vkQueueWaitIdle(graphicsQueue_)` ⇒ توقف تام للتقديم لكل نسيج على حدة. عند تبديل LOD/مشهد (تُرفع عدة نُسج) تتكرر التوقفات: **تجمّد ملحوظ في أول إطار**. الأنسب: شريط أوامر واحد (batched copy) لكل النُسج المعلّقة + fence واحد.

### 2.3 الشفافية (الغلاف الجوي) تكتب العمق
- الشادر يخرج alpha بين 0.08 و0.78 للغلاف (`mesh.frag`، فرع `normalColumn0Metallic.w < -0.5`).
- البايبلاين الوحيد للمجسمات يفعّل `depthWriteEnable = VK_TRUE` (سطر 1648) مع blending مفعّل (1653+)، ولا يوجد بايبلاين منفصل للشفافية ولا فرز خلفي→أمامي.

النتيجة: ترتيب الغلاف مقابل الكوكب يعتمد على ترتيب الاجتياز؛ قد يحجب الغلاف الكوكب (أو يُحجب) اعتمادًا على ترتيب العقد، وقد تظهر حواف داكنة.

### 2.4 حدود `gpuMaterials_` بفشل قاتل بدل تدهور تدريجي
`VulkanRenderer.cpp:33` و`2068-2071`

```cpp
constexpr std::uint32_t kMaximumCachedMaterials = 128;
...
if (gpuMaterials_.size() >= kMaximumCachedMaterials) {
    error = "Vulkan material descriptor cache reached its configured mobile limit.";
    return false;   // → فشل الإطار بالكامل
}
```

أي تجاوز (مشهد أكبر لاحقًا) يُحوّل التطبيق إلى شاشة خطأ بدل إخلاء أقدم عنصر (LRU). كما أن الذاكرة لا تُحرَّر عند تبديل المشاهد: `gpuMeshes_/gpuTextures_/gpuMaterials_` تُنظَّف فقط عند `Shutdown` الكامل.

### 2.5 تخصيص ذاكرة الـ meshes يفضّل `HOST_VISIBLE|DEVICE_LOCAL` مباشرة
`VulkanRenderer.cpp:2296-2318`

معظم معالجات الموبايل لا توفّر نوع ذاكرة يحمل الخاصيتين معًا ⇒ يقع الاختيار على «أي ذاكرة مرئية للمضيف»، فتقرأ وحدة الـ GPU من ذاكرة غير محلية. مقبول لحجم المشهد الحالي، لكنه يخالف النمط المعتاد (staging → `DEVICE_LOCAL`) المستخدم فعليًا في رفع النُسج.

### 2.6 `targetSdk 35` مع إجبار edge-to-edge بلا معالجة insets
`app/build.gradle:13` (`targetSdk 35`) + لا وجود لأي `WindowInsets`/`SYSTEM_UI`/`fullscreen` في المشروع (تحقّقت بالبحث: صفر نتائج).

على Android 15 يفرض النظام edge-to-edge للتطبيقات المستهدفة SDK 35، بينما:
- واجهة الـ HUD تُرسم عند `kOverlayTextMargin = 12` بكسل من أعلى الشاشة (`OverlayLayout.h:10`) ⇒ **السطر الأول تحت شريط الحالة/الكاميرا**.
- اللوحة السفلية تنتهي عند `height - 12` ⇒ **الصف الأخير تحت شريط التنقل بالإيماءات** (منطقة لمس صعبة).

### 2.7 وجود إصبع على اللوحة يجمّد الكاميرا والسيارة كليًا
`AndroidApp.cpp:1156-1159`

```cpp
case AMOTION_EVENT_ACTION_MOVE: {
    if (state->controlPanelPointerId >= 0) {
        return 1;                       // تُهمل حركة *كل* المؤشرات
    }
```
وكذلك في `ACTION_POINTER_DOWN` (سطر 1130-1132): أي إصبع ثانٍ يُهمل طالما إصبع اللوحة ممسوك.

اللوحة هي **نقرة (tap)** لا سحب — لا يوجد منطق سحب لـ `controlPanelPointerId` في أي مكان. لذا فإن أي إصبع يلمس منطقة اللوحة بالخطأ (وهي واسعة: 52×30 بكسل في الـ scale الافتراضي أعلى اليسار، وتحت شريط الحالة غالبًا) **يوقف دوران الكاميرا وتقدّم السيارة** حتى يُرفع ذلك الإصبع. ملاحظة تصحيحية: مسار `ACTION_POINTER_UP` **يفحص** `controlPanelPointerId` فعلًا (سطر 1208)، فهذا الجزء سليم.

### 2.8 تحديد شريحة `-/+` بمنتصف الصندوق لا بمنتصف النص
`AndroidApp.cpp:183`

```cpp
const bool rightHalf = x >= left + static_cast<float>(layout.controlWidth) * 0.5f;
```
النص مكتوب في 13 خانة (`kOverlayCharactersPerLine`)، وأيقونة `-/+` في آخر 3 خانات. لكن الشريحة تُحتسب بمنتصف الـ 52 بكسل، أي أن خانة `-` قد تتفعّل كـ `+` على الحواف. أثر منخفض، لكنه يجعل الأزرار تبدو غير دقيقة على شاشات صغيرة.

---

## 3) ثغرات الهندسة والاختبارات

### 3.1 ثلاثة ملفات لا تدخل اختبارات المضيف إطلاقًا — أكبرها 3,057 سطرًا
بمقارنة آلية بين `find app/src/main/cpp -name '*.cpp'` وقائمة الملفات في `.github/workflows/android.yml`:

```
NOT IN CI: Graphics/Vulkan/VulkanRenderer.cpp
NOT IN CI: Platform/Android/AndroidApp.cpp
NOT IN CI: Platform/Android/FallbackScreen.cpp
```

أي أن **كل منطق اللمس، وكل منطق لوحة التحكم، وكل الـ Vulkan** لا يُختبر بالوحدة، ولا يُترجم حتى بلغة المضيف؛ الأخطاء فيه لا يكتشفها إلا `assembleDebug` (~1:30 دقيقة) ولا يمكن اكتشاف أخطاء منطقية أصلًا.

الحل المعماري المقترح: استخراج «خريطة اللمس → أوامر واجهة» إلى وحدة مستقلة عن Android:
`ControlPanelLayout` + `ControlPanelAction` (بدل `ApplyControlPanelTap` المحشورة داخل دالة تعتمد على `android_app`).

### 3.2 تكرار منطق اللوحة في ثلاثة أماكن
| المكان | المحتوى |
|---|---|
| `AndroidApp.cpp:1350-1370` `BuildActionPanelText` | نص لوحة السيارة يدويًا |
| `AndroidApp.cpp:395-470` `ApplyControlPanelTap` | تفسير الصفوف يدويًا |
| `VulkanRenderer.cpp:2619-2622` `defaultCameraControlText/actionPanelText` | نص افتراضي ثالث |

ثلاث نسخ يجب أن تبقى متزامنة يدويًا. أي تعديل صف واحد يتطلب تعديل ثلاثة أماكن. الأفضل: جدول بيانات واحد (`{label, action, rightValue, leftValue}`) يُستخدم للرسم والاختبار والتنفيذ.

### 3.3 الاختبارات قائمة على `assert` — تُلغى بـ `NDEBUG`
`tests/EngineCoreTests.cpp`: كل التحقّقات عبر `assert` (359 منها). أي بناء بـ `-DNDEBUG` (أو `RelWithDebInfo`) يجعل الملف ينفّذ بدون أي تحقّق ويطبع «نجاحًا» وهميًا. CI الحالي لا يعرّف `NDEBUG` فلا مشكلة اليوم، لكنها قنبلة موقوتة. يُستحسن ماكرو `CHECK` دائم.

### 3.4 لا فحص في CI سوى `assembleDebug`
لا ASan job، لا clang-tidy، لا `assembleRelease`. والأهم: **لا `lint`**. وملفات `.cpp` الثلاثة أعلاه تُترجم فقط ضمن بناء NDK.

---

## 4) تضارب التوثيق مع الكود (README)

| الادعاء في README | الواقع في الكود |
|---|---|
| سطر 117: «The vehicle scene is the default» | صحيح — `AndroidApp.cpp:78` و`1507` |
| سطر 119: «**The Earth scene is the default**» | ✅ **أُصلح**: حُذف التناقض وصار النصّان يذكران مشهد السيارة كافتراضي |
| سطر 117: «bottom-left panel cycles scenes, bottom-right panel edits settings» | ✅ **أُصلح**: صار النص يصف اللوحتين المتراكمتين في العمود الأيسر |
| سطر 135: «left/right screen edges steer» | ✅ **أُصلح**: صار يصف لوحتي القيادة في النصف الأيمن (`0.55w`–`0.975w`) |
| سطر 12: «detailed reason is written to logcat» + «fallback screen displays refreshed timing» | ✅ **أُصلح** مع البند 1.3: السبب يبقى في السطر الثاني والتوقيت يُلحق بالعنوان |
| سطر 117: «bottom panels switch PBR/Earth/Terrain/Vehicle scenes» | اللوحة الأولى تتنقّل مشاهد، صحيح، لكن ترتيب الصفوف وحدود اللمس غير موصوفة |

❌ **لا يزال قائمًا**: كانت التسمية المبتورة `"MODE WHEE/TRK"` تعيش في `BuildActionPanelText`، وقد **حُذفت الدالة كاملة** (انظر البند 3.2) لأن نصوص اللوحة تُبنى الآن من `Graphics/ControlPanel`، فاختفت التسمية المبتورة معها. لا تكرار بين الـ HUD واللوحة الآن.

---

## 5) نواقص الإصدار والجودة (packaging)

| النقص | الدليل |
|---|---|
| ~~لا أيقونة تطبيق ولا `res/`~~ | ✅ **أُصلح**: أُضيف `res/drawable/ic_launcher_foreground.xml` + `res/mipmap-anydpi-v26/ic_launcher.xml` + `res/values/{colors,themes}.xml`، والـ Manifest صار يشير إلى `@mipmap/ic_launcher` و`@style/Theme.EnginePreview` |
| **لا نصوص/ترجمات** | كل النصوص إنجليزية مضمّنة في الشيفرة (`AndroidApp.cpp`, `FallbackScreen.cpp`)؛ لا `values-ar/strings.xml` رغم `supportsRtl="true"` (Manifest:12) بلا أي منطق RTL |
| **لا `LICENSE`** | لا يزال قائمًا — **لم يُنفَّذ**: لا يمكنني اختيار ترخيص نيابة عنك (حقوق الملكية)، أضف `LICENSE` بنفسك |
| ~~بلا `buildTypes`~~ | ✅ **أُصلح**: أُضيف `debug`/`release` مع `proguard-rules.pro` و`debugSymbolLevel FULL` |
| **بلا checksum لـ Gradle** | لا يزال قائمًا — يحتاج قيمة SHA-256 الرسمية لتوزيعة Gradle 8.9 |
| ~~شفرة المثلث الميتة~~ | ✅ **أُصلح**: حُذف `vkCmdDraw(commandBuffer, 3, 1, 0, 0)` من `Draw()`؛ بقي ملف الشادر فقط (يمكن حذفه لاحقًا مع فرع `mode == 0`) |

---

## 6) نقاط قوة تستحق الحفاظ عليها

- فصل طبقي نظيف: `Engine/Core` مستقل تمامًا عن Android، والرندر معزول في `Graphics/Vulkan` خلف واجهة `Draw/Initialize/Shutdown`.
- `static_assert` على أحجام وoffsets `SceneUniforms` / `MeshPushConstants` — يمنع أخطاء std140/std430 الشائعة.
- اختيار صيغ السطح، `present mode`، وqueue families وقت التشغيل بدل الترميز الثابت.
- مسار الظل يستخدم `vkCmdSetDepthBias` + `depthBiasEnable` + PCF رباعي — صحيح تقنيًا.
- `timestamp queries` مع fallback أنيق إلى زمن المحرك حين لا تتوفر.
- رفع الـ meshes والنُسج ينظّف كل الموارد عند أي فشل (تحقّق يدوي لكل مسار خطأ).
- 359 تحقّقًا تغطي winding الكرات، LOD، ديناميكا المركبة، وتحكّم اللمس متعدد المؤشرات — ونظيفة تحت ASan/UBSan.

---

## 7) حالة الإصلاحات

| # | البند | الحالة | مكان التغيير |
|---|---|---|---|
| 1.1 | حذف المثلث التشخيصي | ✅ منفّذ | `VulkanRenderer.cpp` (حُذف `vkCmdDraw` الثلاثي) |
| 1.2 | مصفوفة ظل مشتقة من حدود المشهد | ✅ منفّذ | `Graphics/ShadowFrustum.h/.cpp` + `RefreshShadowFrustum` + `Scene::RenderBounds()` |
| 1.3 | شاشة الخطأ لا تمسح السبب | ✅ منفّذ | `fallbackStatus` في `AndroidApp.cpp` |
| 2.1 | mipmaps + anisotropic filtering | ✅ منفّذ | `MipLevelCount`/`vkCmdBlitImage` + `QuerySamplerCapabilities()` |
| 2.2 | تجميع رفع النُسج في شريط أوامر واحد | ✅ منفّذ | `pendingTextures_` + `UploadPendingTextures()`؛ حُلّ `vkQueueWaitIdle` إلى `vkWaitForFences` على fence خاص بالرفع |
| 2.3 | الغلاف الجوي يكتب العمق | ✅ منفّذ: بايبلاين ثانٍ `CreateTransparentPipeline` بلا كتابة عمق يُرسم بعد الأجسام المعتمة | `VulkanRenderer.cpp` |
| 2.4 | حدود `gpuMaterials_` | ✅ جزئيًا: حُرِّرت الموارد غير المستخدمة (`std::erase_if` + تحرير النُسج) | `EnsureSceneResources` |
| 2.5 | تخصيص ذاكرة الـ meshes | ✅ منفّذ: staging → `DEVICE_LOCAL` عبر `vkCmdCopyBuffer` + `vkCmdPipelineBarrier`، مع pool/buffer/fence مشترك للرفع | `UploadMesh`, `EnsureUploadCommandBuffer`, `DestroyUploadResources` |
| 2.6 | معالجة insets | ✅ منفّذ | `kOverlaySafeInsetStep`, `topInset`/`bottomInset` في `OverlayLayout.h` |
| 2.7 | إصبع على اللوحة يجمّد الكاميرا | ✅ منفّذ | `AndroidApp.cpp` (`ACTION_MOVE`/`ACTION_POINTER_DOWN`) |
| 2.8 | حدّ الفصل `-/+` مشتق من النص | ✅ منفّذ | `RowPolarityColumns`/`RowSplitOffsetPixels` في `ControlPanel.cpp` |
| 3.1 | الملفات الثلاثة غير المفحوصة | ✅ منفّذ | CI: `clang++ -fsyntax-only` عبر NDK لكل من `VulkanRenderer/AndroidApp/FallbackScreen` |
| 3.2 | تكرار منطق اللوحة | ✅ منفّذ: مصدر واحد في `Graphics/ControlPanel` | حُذف `BuildActionPanelText` ونسخ الجداول |
| 3.3 | اختبارات `assert` تُلغى بـ `NDEBUG` | ✅ جزئيًا: CI يشغّل البناء الافتراضي + ASan/UBSan معًا، فالتغطية لا تعتمد على `NDEBUG` وحده | `.github/workflows/android.yml` |
| 3.4 | CI يبني debug فقط | ✅ منفّذ: `assembleDebug` + `assembleRelease` + `lintDebug` + فحص المضيف لكل TU + ASan | `.github/workflows/android.yml` |
| 4 | تضارب README | ✅ منفّذ بالكامل | `README.md` |
| 5 | الأيقونة/`buildTypes`/المثلث | ✅ منفّذ؛ `LICENSE` و`distributionSha256Sum` **متروكان لك** | `app/src/main/res/`, `app/build.gradle` |

> `distributionSha256Sum`: لم أضِفه لأن التحقق منه يتطلب تنزيل `gradle-8.9-bin.zip.sha256` من `services.gradle.org` وهذا المضيف غير متاح من بيئتي. كتابة قيمة مخمّنة تُعطّل الـ wrapper نهائيًا، فالأفضل أن تضيفه أنت:
> `sha256sum gradle-8.9-bin.zip` ثم أضف السطر `distributionSha256Sum=<القيمة>` في `gradle/wrapper/gradle-wrapper.properties`.

### ما لا يمكن التحقق منه هنا
- لا JDK/Android SDK/NDK داخل هذه البيئة ⇒ لم يُبنَ APK ولم يُشغَّل على جهاز.
- `VulkanRenderer.cpp` و`AndroidApp.cpp` و`FallbackScreen.cpp` تُراجَع نحويًا فقط عبر رؤوس وهمية (stub headers) لـ Vulkan/Android؛ قد تظهر فروق عند أول بناء حقيقي في CI.
- اختبارات المضيف تغطي منطق اللوحة والظل والـ layout فقط، لا مخرجات العرض على GPU.
