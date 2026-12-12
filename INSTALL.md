# تركيب منظومة الذاكرة في RM

## الطريقة الأولى: عبر git على حاسوبك (الأسلم)

```bash
cd RM
git fetch origin
git checkout -b feature/knowledge-system origin/main
unzip -o ~/Downloads/rm-knowledge-system.zip -d .
python3 tools/kb.py check        # يتعذر نجاحه قبل الترحيل، وهذا مقصود
python3 tools/kb.py check        # بعد إلحاق قسم الدروس في التقريرين حسب docs/knowledge/MIGRATION.md
git add -A
git commit -m "feat(knowledge): add RM knowledge system and self-checking CLI"
git push -u origin feature/knowledge-system
```

ثم افتح Pull Request من GitHub على `feature/knowledge-system`. يُفعَّل فحص CI تلقائياً بعد الدمج.

## الطريقة الثانية: من واجهة GitHub دون أي أداة

1. افتح المستودع، واختر "Add file" ثم "Upload files".
2. ارفع محتويات المجلدات `docs/` و`tools/` و`.github/` من الملف المضغوط.
3. اختر "Create a new branch" ثم "Propose changes" لفتح Pull Request.

## ملاحظة أمنية

لا تضف رمز وصول إلى أي ملف في هذه العملية. الترقية عبر git أو الرفع اليدوي لا تحتاج إلى رمز من المحادثة.
