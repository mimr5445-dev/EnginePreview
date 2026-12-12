# الاستلام النشط

هذا الملف مرآة توافق مع `docs/ARCHITECTURE.md`، وليس مصدراً للحالة.
مصدر الحقيقة الوحيد هو `docs/knowledge/tasks/`؛ تُحدَّث المرآة من حالة المهمة
بعد أوامر `tools/kb.py task` ولا تُستخدم للاستلام اليدوي.

| الحقل | القيمة |
|---|---|
| المهمة | `T-033` — استبدال المنظومة بالإصدار المحدّث من `files (1).zip` |
| الحالة | `DONE` |
| المُستلِم | `arena-session-f02587e1` |
| الفرع | `arena/f02587e1-enginepreview` |
| الاستلام | `docs/knowledge/tasks/T-033-استبدال-المنظومة-بالإصدار-المحدّث-من-files-1-zip.md` |
| النتيجة | `docs/knowledge/results/T-033.md` |
| لوحة المهام | `docs/PROGRESS.md` |
| الإجراء التالي | اختيار مهمة جديدة عبر `python3 tools/kb.py task next --agent <معرّفك> --claim` |
| التسليم | استخدم `python3 tools/kb.py task release T-033 --agent <معرّفك> --note "..."` |
