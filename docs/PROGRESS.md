# لوحة التقدم

آخر تحديث: 2026-12-12 | المرحلة الحالية: 0/9 | المهمة الحالية: T-032 — `IN_PROGRESS`

> مرجع الحالات والمهام هو `docs/AGENT_CONSTITUTION.md`. لا تُرفع أي مهمة إلى
> `DONE` دون بلوغ مستواها المطلوب. الترتيب ملزم، ولا يجوز تجاوز مهمة متوقفة.

## تنبيه للحالة الحالية

- خط الأساس T-000 تحقق على `main` عند الالتزام
  `06d1fc58810d33e223655623f6640ef21a1e97ac`، ونجح اختبار المضيف وبناء
  APK في CI.
- يوجد عمل سابق غير مدموج على فرع `arena/f02587e1-enginepreview` لتطوير
  اللعبة. وجوده لا يغيّر نتيجة خط الأساس، ولا يجوز اعتباره مدموجاً في `main`.
- **T-000 أُغلقت** بعد نجاح اختبارات المضيف وبناء APK في CI. لا يوجد
  استلام نشط حالياً، والتفاصيل في `CURRENT_TASK.md`.
- **T-002 اكتملت** كجرد مكتوب في `GAPS.md`؛ لا ترفع مستويات الأنظمة ولا تغني عن T-001.
- **طلب المالك المباشر:** تركيب `files.zip` القادم من Google Drive كنظام معرفة ومعمارية للمستودع ضمن T-032. لا يُنفّذ ترحيل M-01–M-07 أو تغيير الهوية ضمن التركيب.
- **T-001 متوقفة** حتى يرسل المالك APK المثبّت وسجل
  `adb logcat -s EnginePreview` وصور الشاشة من Note 20 Ultra.
- **تفويض المالك بتاريخ 2026-12-12:** متابعة التغييرات والاختبارات والبناء
  فقط. يجوز تجاوز توقف T-001 للعمل القابل للتحقق على المضيف/CI، لكن لا
  تُمنح `DEVICE_VERIFIED` أو `PERF_VERIFIED` أو `DONE` لأي مهمة تتطلب دليلاً
  من الهاتف دون هذا الدليل.
- تعارض الأسماء `EnginePreview` / `RM` / `Frontline Command` موثّق في
  `PROJECT_BRIEF.md` ويحتاج حسم D-001 قبل T-010.

## المهام

| المرحلة | المهمة | الاسم | الحالة | المستوى المطلوب | المستوى المحقق | التقرير |
|---|---|---|---|---|---|---|
| 0 | T-000 | خط البناء والاختبارات واستكمال نظام الاستلام | DONE | HOST_TESTED, CI_BUILT | HOST_TESTED, CI_BUILT | reports/T-000.md |
| 0 | T-001 | التشغيل على الجهاز | BLOCKED | DEVICE_VERIFIED | — | — |
| 0 | T-002 | جرد النواقص الفعلية | DONE | DONE | DONE | reports/T-002.md |
| 0 | T-003 | قرار الهوية والواجهة الافتراضية | BLOCKED: D-001 | DONE | — | — |
| 1 | T-004 | توقيع ثابت ونشر تلقائي | BLOCKED: D-002 | DEVICE_VERIFIED | — | — |
| 1 | T-005 | تكامل Obtainium | TODO | DONE | — | — |
| 2 | T-006 | نقل منطق اللعبة | TODO | CI_BUILT | — | — |
| 2 | T-007 | تقسيم AndroidApp.cpp | TODO | DEVICE_VERIFIED | — | — |
| 2 | T-008 | تقسيم VulkanRenderer.cpp | TODO | DEVICE_VERIFIED | — | — |
| 2 | T-009 | ترجمة الـShaders داخل البناء | TODO | DEVICE_VERIFIED | — | — |
| 2 | T-010 | توحيد الهوية | BLOCKED: T-003, D-001 | DEVICE_VERIFIED | — | — |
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
| 7 | T-027 | طبقة الصوت | BLOCKED: D-003 | DEVICE_VERIFIED | — | — |
| 7 | T-028 | الصوت ثلاثي الأبعاد | TODO | DEVICE_VERIFIED | — | — |
| 8 | T-029 | كوكب واسع مع تضاريس حقيقية | TODO | PERF_VERIFIED | — | — |
| 8 | T-030 | مستورد glTF | BLOCKED: D-004 | DEVICE_VERIFIED | — | — |
| 8 | T-031 | مركبات بفيزياء وتصادم | TODO | DEVICE_VERIFIED | — | — |
| 9 | T-032 | تركيب منظومة المعرفة من `files.zip` | IN_PROGRESS | DONE | — | — |

**ملخص:** مكتمل 2 من 33 (6%) | محجوب: 6 | قيد التنفيذ: 1 (T-032)

## أسئلة وقرارات تحتاج المالك

1. **D-001:** هل يفتح APK اللعبة مباشرة أم واجهة EnginePreview/RM تحتوي
   اللعبة؟ وما الاسم والمعرّف الدائمان؟ يوقف T-003 وT-010.
2. **D-002:** هل تتم الموافقة على توقيع Release والنشر التلقائي؟ يوقف T-004.
3. **D-003:** ما مكتبة/طبقة الصوت المعتمدة؟ يوقف T-027.
4. **D-004:** هل تتم الموافقة على مكتبة قراءة glTF؟ يوقف T-030.

## المطلوب الآن

- استكمال تركيب منظومة المعرفة وفحص `python3 tools/kb.py check`.
- حسم D-001 قبل T-003: هل يفتح APK اللعبة مباشرة أم واجهة
  EnginePreview/RM؟ وما الاسم والمعرّف الدائمان؟
- إرسال نتائج T-001 من Note 20 Ultra لإغلاق التحقق المؤجل لاحقاً.
- لا يبدأ الوكيل T-003 أو يغيّر الاسم/`applicationId` قبل قرار المالك.
