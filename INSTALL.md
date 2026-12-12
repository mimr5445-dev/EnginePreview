# تركيب منظومة RM في المستودع

## الطريقة الأولى: عبر git على حاسوبك

```bash
cd RM
git fetch origin
git checkout -b feature/project-system origin/main
unzip -o ~/Downloads/rm-knowledge-system.zip -d .
python3 tools/kb.py check
git add -A
git commit -m "feat: add autonomous task system, knowledge base and self-checking CLI"
git push -u origin feature/project-system
```

ثم افتح Pull Request على `feature/project-system`، وادمجه بعد نجاح فحص `knowledge-check`.

ملاحظة: `docs/PROGRESS.md` يُستبدل بنسخة مولّدة من المهام. الحالة الفعلية موجودة في `docs/knowledge/tasks/`، والنسخة القديمة يمكن الرجوع إليها في تاريخ git.

## الطريقة الثانية: من واجهة GitHub دون أي أداة

1. افتح المستودع، واختر **Add file ← Upload files**.
2. ارفع محتويات `docs/` و`tools/` و`.github/` من الملف المضغوط.
3. اختر **Create a new branch** ثم **Propose changes**، ثم **Create pull request**.

## بعد الدمج

أي وكيل أو مطور يبدأ بـ:

```bash
python3 tools/kb.py onboard
```

## ملاحظة أمنية

لا تضف رمز وصول إلى أي ملف في هذه العملية. التركيب لا يحتاج إلى رمز من المحادثة.
