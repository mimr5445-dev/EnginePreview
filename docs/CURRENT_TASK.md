# الاستلام النشط

هذا الملف مرآة توافق مع `docs/ARCHITECTURE.md`، وليس مصدراً للحالة.
مصدر الحقيقة الوحيد هو `docs/knowledge/tasks/`؛ تُحدَّث المرآة من حالة المهمة
بعد أوامر `tools/kb.py task` ولا تُستخدم للاستلام اليدوي.

| الحقل | القيمة |
|---|---|
| المهمة | `M-02` — نقل WarGame إلى samples/android |
| الحالة | `IN_PROGRESS` |
| المُستلِم | `arena-session-f02587e1` |
| الفرع | `arena/f02587e1-enginepreview` |
| الاستلام | `docs/knowledge/tasks/M-02-نقل-WarGame-إلى-samples-android.md` |
| النتيجة | `docs/knowledge/results/M-02.md` |
| لوحة المهام | `docs/PROGRESS.md` |
| الإجراء التالي | فتح PR وتشغيل فحص المعرفة وبناء Android |
| التسليم | استخدم `python3 tools/kb.py task release M-02 --agent <معرّفك> --note "..."` |
