# الاستلام النشط

هذا الملف مرآة توافق مع `docs/ARCHITECTURE.md`، وليس مصدراً للحالة.
مصدر الحقيقة الوحيد هو `docs/knowledge/tasks/`؛ تُحدَّث المرآة من حالة المهمة
بعد أوامر `tools/kb.py task` ولا تُستخدم للاستلام اليدوي.

| الحقل | القيمة |
|---|---|
| المهمة | `M-01` — نقل منطق اللعبة إلى samples |
| الحالة | `DONE` |
| المُستلِم | `arena-session-f02587e1` |
| الفرع | `arena/f02587e1-enginepreview` |
| الاستلام | `docs/knowledge/tasks/M-01-نقل-منطق-اللعبة-إلى-samples.md` |
| النتيجة | `docs/knowledge/results/M-01.md` |
| لوحة المهام | `docs/PROGRESS.md` |
| الإجراء التالي | اختيار M-02 بعد دمج PR #16 عبر `task next --claim` |
| التسليم | استخدم `python3 tools/kb.py task release <ID> --agent <معرّفك> --note "..."` |
