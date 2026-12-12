# لوحة التقدم

آخر تحديث: 2026-12-12 | المرحلة الحالية: 9 | المهمة الحالية: T-033 — `IN_PROGRESS`

> المرجع الحالي هو `docs/ARCHITECTURE.md` وذاكرة `docs/knowledge/`. يبقى
> `docs/AGENT_CONSTITUTION.md` سجلاً تاريخياً للخريطة القديمة. لا تُرفع مهمة إلى
> `DONE` دون بلوغ مستواها، ولا يجوز تجاوز مهمة متوقفة دون تفويض المالك.

## تنبيه للحالة الحالية

- خط الأساس T-000 تحقق على `main` عند الالتزام
  `06d1fc58810d33e223655623f6640ef21a1e97ac`، ونجح اختبار المضيف وبناء
  APK في CI.
- اللعبة الحالية `Frontline Command` عينة داخل `app/` وليست مرجعاً
  لمعمارية المحرك. نقلها إلى `samples/` ضمن M-01/M-02 لم يبدأ.
- **T-000 أُغلقت** بعد نجاح اختبارات المضيف وبناء APK في CI.
- **T-002 اكتملت** كجرد مكتوب في `GAPS.md`؛ لا ترفع مستويات الأنظمة ولا تغني عن T-001.
- **طلب المالك المباشر:** تركيب `files.zip` القادم من Google Drive كنظام معرفة ومعمارية للمستودع ضمن T-032. لا يُنفّذ ترحيل M-01–M-07 أو تغيير الهوية ضمن التركيب.
- **T-001 متوقفة** حتى يصل APK المثبّت وصور وسجل/ملف تشخيص من داخل
  التطبيق على Note 20 Ultra. المالك لا يملك حاسوباً ثانياً؛ لا يُشترط
  `adb` عند توفر شاشة التشخيص والمشاركة وفق I-0001.
- **تفويض المالك بتاريخ 2026-12-12:** متابعة التغييرات والاختبارات والبناء
  فقط. يجوز تجاوز توقف T-001 للعمل القابل للتحقق على المضيف/CI، لكن لا
  تُمنح `DEVICE_VERIFIED` أو `PERF_VERIFIED` أو `DONE` لأي مهمة تتطلب دليلاً
  من الهاتف دون هذا الدليل.
- اسم المشروع والمستودع والتطبيق المعروض أصبح `RM` في المعمارية الجديدة.
  ما زال `applicationId` النهائي مقترحاً (`dev.mimr5445.rm`) ويحتاج D-002
  قبل M-07/T-010.

## مهام الترحيل إلى معمارية RM

مصدرها القسم 9 من `docs/ARCHITECTURE.md`، وتسبق T-011. لم تبدأ بعد ضمن
T-032؛ تركيب نظام المعرفة لا يغيّر بنية الشيفرة.

| المهمة | الاسم | الحالة | المستوى المطلوب | المستوى المحقق | التقرير |
|---|---|---|---|---|---|
| M-01 | نقل `TacticsGame` إلى `samples/frontline_command/` | BLOCKED: D-003 | L2, L3 | — | — |
| M-02 | نقل `WarGame` إلى `samples/frontline_command/android/` | BLOCKED: D-003 | L2, L3 | — | — |
| M-03 | تقسيم `AndroidApp.cpp` إلى `platform/android/native/` | TODO | L4 | — | — |
| M-04 | تقسيم `VulkanRenderer.cpp` إلى `engine/render/vulkan/` | TODO | L4 | — | — |
| M-05 | ترجمة الـShaders داخل البناء وفحص انحراف SPIR-V | TODO | L4 | — | — |
| M-06 | تفعيل `tools/check_layers.py` في CI | TODO | L2, L3 | — | — |
| M-07 | توحيد الهوية إلى RM في Manifest وCMake وGradle وCI | BLOCKED: D-002, D-003 | L4 | — | — |

**توافق الخريطة القديمة:** M-01/M-02 يحلان محل T-006، وM-03 يحل محل
T-007، وM-04 محل T-008، وM-05 محل T-009، وM-07 محل T-010. لا تُنفّذ
الصفوف القديمة بالتوازي مع بدائلها الجديدة.

## المهام الوظيفية

| المرحلة | المهمة | الاسم | الحالة | المستوى المطلوب | المستوى المحقق | التقرير |
|---|---|---|---|---|---|---|
| 0 | T-000 | خط البناء والاختبارات واستكمال نظام الاستلام | DONE | HOST_TESTED, CI_BUILT | HOST_TESTED, CI_BUILT | reports/T-000.md |
| 0 | T-001 | التشغيل على الجهاز | BLOCKED | DEVICE_VERIFIED | — | — |
| 0 | T-002 | جرد النواقص الفعلية | DONE | DONE | DONE | reports/T-002.md |
| 0 | T-003 | قرار واجهة APK الافتراضية | BLOCKED: واجهة APK | DONE | — | — |
| 1 | T-004 | توقيع ثابت ونشر تلقائي | BLOCKED: موافقة التوقيع والنشر | DEVICE_VERIFIED | — | — |
| 1 | T-005 | تكامل Obtainium | TODO | DONE | — | — |
| 2 | T-006 | نقل منطق اللعبة | TODO | CI_BUILT | — | — |
| 2 | T-007 | تقسيم AndroidApp.cpp | TODO | DEVICE_VERIFIED | — | — |
| 2 | T-008 | تقسيم VulkanRenderer.cpp | TODO | DEVICE_VERIFIED | — | — |
| 2 | T-009 | ترجمة الـShaders داخل البناء | TODO | DEVICE_VERIFIED | — | — |
| 2 | T-010 | توحيد الهوية | BLOCKED: M-07, D-002, D-003 | DEVICE_VERIFIED | — | — |
| 3 | T-011 | أدوات القياس | TODO | DEVICE_VERIFIED | — | — |
| 3 | T-012 | Frustum Culling | TODO | PERF_VERIFIED | — | — |
| 3 | T-013 | Instancing وBatching | TODO | PERF_VERIFIED | — | — |
| 3 | T-014 | ضغط الـTextures | TODO | PERF_VERIFIED | — | — |
| 3 | T-015 | Asset Streaming للتضاريس | TODO | PERF_VERIFIED | — | — |
| 3 | T-016 | LOD عام للـMeshes | TODO | PERF_VERIFIED | — | — |
| 4 | T-017 | ظلال متعددة المستويات | TODO | PERF_VERIFIED | — | — |
| 4 | T-018 | Image-Based Lighting مع فلترة | TODO | DEVICE_VERIFIED | — | — |
| 4 | T-019 | Tone Mapping وضبط الألوان | TODO | DEVICE_VERIFIED | — | — |
| 5 | T-020 | السماء والشمس والقمر ودورة الليل والنهار | TODO | DEVICE_VERIFIED | — | — |
| 5 | T-021 | السحب والضباب | TODO | PERF_VERIFIED | — | — |
| 5 | T-022 | الطقس: مطر، ثلج، رياح | TODO | DEVICE_VERIFIED | — | — |
| 5 | T-023 | المياه والانعكاسات | TODO | DEVICE_VERIFIED | — | — |
| 6 | T-024 | كشف التصادم والـRaycasting | TODO | HOST_TESTED | — | — |
| 6 | T-025 | Rigid Bodies بسيطة | TODO | HOST_TESTED, DEVICE_VERIFIED | — | — |
| 6 | T-026 | Physics Loop بخطوة زمنية ثابتة | TODO | HOST_TESTED | — | — |
| 7 | T-027 | طبقة الصوت | BLOCKED: D-006 | DEVICE_VERIFIED | — | — |
| 7 | T-028 | الصوت ثلاثي الأبعاد | TODO | DEVICE_VERIFIED | — | — |
| 8 | T-029 | كوكب واسع مع تضاريس حقيقية | TODO | PERF_VERIFIED | — | — |
| 8 | T-030 | مستورد glTF | BLOCKED: D-007 | DEVICE_VERIFIED | — | — |
| 8 | T-031 | مركبات بفيزياء وتصادم | TODO | DEVICE_VERIFIED | — | — |
| 9 | T-032 | تركيب منظومة المعرفة من `files.zip` | DONE | DONE | L2, L3 | reports/T-032.md |
| 9 | T-033 | استبدال المنظومة بالإصدار المحدّث `files (1).zip` | IN_PROGRESS | DONE | — | — |

**ملخص:** مكتمل 3 من 34 (9%) | محجوب قديم: 6 + ترحيل: 3 | قيد التنفيذ: 1 (T-033)

## القرارات في المعمارية الحالية

المرجع هو القسم 10 من `docs/ARCHITECTURE.md`؛ أرقام القرارات أدناه تحل محل
ترقيم الدستور التاريخي.

1. **D-001 — محسوم:** اسم المستودع والمشروع والتطبيق المعروض `RM`.
2. **D-002:** تأكيد `applicationId`، المقترح `dev.mimr5445.rm`؛ يوقف
   M-07/T-010 قبل أول إصدار عام.
3. **D-003:** تأكيد مصير العينة، المقترح `samples/frontline_command/`؛
   يوقف M-01/M-02.
4. **D-004:** تأكيد `minSdk 29` وVulkan 1.1؛ يوقف بوابة الإصدار 0.2.0.
5. **D-005:** مكتبة الفيزياء، المقترح Jolt بعد ADR؛ يوقف 0.7.0.
6. **D-006:** مكتبة/طبقة الصوت، المقترح AAudio ثم FMOD بعد ADR؛ يوقف
   T-027 و0.8.0.
7. **D-007:** مكتبة glTF، المقترح fastgltf بعد ADR؛ يوقف T-030 و0.9.0.
8. **D-008:** مصدر بيانات الحدود الجغرافية وترخيصها؛ يوقف T-029 و0.5.0.
9. **موافقة تشغيلية بلا رقم قرار حالي:** توقيع Release والنشر التلقائي
   وGitHub Secrets؛ يوقف T-004.

## المطلوب الآن

- إكمال T-032 وتشغيل `python3 tools/kb.py check` وفحص CI للـPR.
- بعد التركيب، حسم D-003 قبل M-01/M-02، وD-002 قبل M-07.
- إرسال دليل T-001 من الهاتف عند توفره؛ لا يُغلق تحقق الجهاز بالبرمجة.
- لا يبدأ الوكيل ترحيل البنية أو يغيّر `applicationId` ضمن T-032.
