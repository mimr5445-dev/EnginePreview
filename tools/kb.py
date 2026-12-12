#!/usr/bin/env python3
"""ذاكرة RM المتراكمة: فشل، ملاحظات، أفكار، مهارات، وسجل زمني لا يُحذف منه شيء.

الأوامر:
  python3 tools/kb.py onboard                         اقرأ هذا أولاً قبل أي عمل
  python3 tools/kb.py new failure --author A --title T --what W --why Y --fix X --prevent P [--task T-XXX] [--tags a,b]
  python3 tools/kb.py new note    --author A --title T --body B [--task T-XXX] [--tags a,b]
  python3 tools/kb.py new idea    --author A --title T --body B [--task T-XXX] [--tags a,b]
  python3 tools/kb.py new skill   --author A --title T --category C --when W --steps S --evidence E [--tags a,b]
  python3 tools/kb.py log         --author A --task T-XXX --summary S [--ref R]
  python3 tools/kb.py search TAG
  python3 tools/kb.py check                           يفشل إن كانت المنظومة غير مكتملة
"""
import argparse
import os
import re
import signal
import sys
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
K = ROOT / "docs" / "knowledge"
LEDGER = K / "LEDGER.md"
PROGRESS = ROOT / "docs" / "PROGRESS.md"
REPORTS = ROOT / "docs" / "reports"

KINDS = {"failure": ("failures", "F"), "note": ("notes", "N"),
         "idea": ("ideas", "I"), "skill": ("skills", "S")}
CATEGORIES = ["process", "android", "rendering", "architecture", "debugging",
              "performance", "docs", "git", "testing"]
REQUIRED_HEADINGS = {
    "failure": ["## ما حدث", "## السبب", "## الإصلاح", "## الوقاية"],
    "note": ["## الملاحظة"],
    "idea": ["## الفكرة", "## الدليل"],
    "skill": ["## متى تُستخدم", "## الخطوات", "## الدليل"],
}
REQUIRED_META = {
    "failure": ["id", "title", "author", "date", "tags"],
    "note": ["id", "title", "author", "date", "tags"],
    "idea": ["id", "title", "author", "date", "tags", "status"],
    "skill": ["id", "title", "author", "date", "tags", "category", "evidence"],
}


def today():
    return os.environ.get("KB_DATE") or datetime.now(timezone.utc).date().isoformat()


def slugify(text):
    s = re.sub(r"[^\w\u064B-\u065F\u0670\-]+", "-", text.strip(), flags=re.UNICODE).strip("-")
    return s[:50] or "entry"


def read_entry(path):
    text = path.read_text(encoding="utf-8")
    m = re.match(r"---\n(.*?)\n---\n(.*)", text, re.S)
    if not m:
        return None, text
    meta = {}
    for line in m.group(1).splitlines():
        if ":" in line:
            k, v = line.split(":", 1)
            v = v.strip()
            if v.startswith("["):
                v = [x.strip() for x in v.strip("[]").split(",") if x.strip()]
            meta[k.strip()] = v
    return meta, m.group(2)


def write_entry(path, meta, body):
    lines = ["---"]
    for k, v in meta.items():
        if isinstance(v, list):
            v = "[" + ", ".join(v) + "]"
        lines.append(f"{k}: {v}")
    lines.append("---")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(lines) + "\n\n" + body.strip() + "\n", encoding="utf-8")


def all_entries():
    for kind, (folder, _) in KINDS.items():
        base = K / folder
        if not base.exists():
            continue
        for p in sorted(base.rglob("*.md")):
            if p.name.lower() == "readme.md":
                continue
            meta, body = read_entry(p)
            if meta is not None:
                yield kind, p, meta, body


def next_id(kind):
    _, prefix = KINDS[kind]
    nums = []
    for k, _, meta, _ in all_entries():
        if k == kind and str(meta.get("id", "")).startswith(prefix + "-"):
            nums.append(int(str(meta["id"]).split("-")[-1]))
    return f"{prefix}-{(max(nums) if nums else 0) + 1:04d}"


def ledger_lines():
    if not LEDGER.exists():
        return []
    return [l for l in LEDGER.read_text(encoding="utf-8").splitlines() if re.match(r"^- L-\d{4} \|", l)]


def ledger_add(kind, ref, task, author, summary):
    nums = [int(re.match(r"^- L-(\d{4})", l).group(1)) for l in ledger_lines()]
    lid = f"L-{(max(nums) if nums else 0) + 1:04d}"
    line = f"- {lid} | {today()} | {task or '-'} | {author} | {kind} | {ref or '-'} | {summary}"
    if not LEDGER.exists():
        LEDGER.parent.mkdir(parents=True, exist_ok=True)
        LEDGER.write_text("# السجل الزمني\n\nلا يُحذف منه سطر ولا يُعدَّل. كل حدث جديد يُضاف في الأسفل.\n\n", encoding="utf-8")
    with LEDGER.open("a", encoding="utf-8") as f:
        f.write(line + "\n")
    return lid


def need(value, name):
    if not value or not str(value).strip():
        sys.exit(f"خطأ: الحقل --{name} إلزامي")
    return str(value).strip()


def cmd_new(a):
    kind = a.kind
    author = need(a.author, "author")
    title = need(a.title, "title")
    tags = [t.strip() for t in (a.tags or "").split(",") if t.strip()]
    folder, _ = KINDS[kind]
    eid = next_id(kind)
    meta = {"id": eid, "title": title, "author": author, "date": today(), "tags": tags}
    if a.task:
        meta["task"] = a.task
    if kind == "failure":
        body = (f"## ما حدث\n{need(a.what, 'what')}\n\n## السبب\n{need(a.why, 'why')}\n\n"
                f"## الإصلاح\n{need(a.fix, 'fix')}\n\n## الوقاية\n{need(a.prevent, 'prevent')}")
        path = K / folder / f"{eid}-{slugify(title)}.md"
    elif kind == "note":
        body = f"## الملاحظة\n{need(a.body, 'body')}"
        path = K / folder / f"{eid}-{slugify(title)}.md"
    elif kind == "idea":
        meta["status"] = "open"
        body = f"## الفكرة\n{need(a.body, 'body')}\n\n## الدليل\n{a.evidence or '—'}\n\n## الحالة\nopen"
        path = K / folder / f"{eid}-{slugify(title)}.md"
    else:
        category = need(a.category, "category")
        if category not in CATEGORIES:
            sys.exit(f"خطأ: الفئة يجب أن تكون واحدة من: {', '.join(CATEGORIES)}")
        meta = {"id": eid, "title": title, "author": author, "date": today(),
                "tags": tags, "category": category, "evidence": need(a.evidence, "evidence")}
        body = (f"## متى تُستخدم\n{need(a.when, 'when')}\n\n## الخطوات\n{need(a.steps, 'steps')}\n\n"
                f"## الدليل\n{a.evidence}")
        path = K / folder / category / f"{eid}-{slugify(title)}.md"
    if path.exists():
        sys.exit(f"خطأ: الملف موجود: {path}")
    write_entry(path, meta, body)
    lid = ledger_add(f"new-{kind}", eid, a.task, author, title)
    print(f"{eid} -> {path.relative_to(ROOT)} | {lid}")


def cmd_log(a):
    lid = ledger_add("event", a.ref, a.task, need(a.author, "author"), need(a.summary, "summary"))
    print(lid)


def cmd_search(a):
    hits = 0
    for kind, p, meta, _ in all_entries():
        if a.tag in (meta.get("tags") or []):
            print(f"{meta['id']}  {meta['title']}  [{kind}]  {p.relative_to(ROOT)}")
            hits += 1
    if not hits:
        print("لا نتائج")


def cmd_onboard(_):
    print("=== اقرأ بهذا الترتيب قبل أي عمل ===")
    order = ["docs/knowledge/PHILOSOPHY.md", "docs/knowledge/HORIZONS.md",
             "docs/ARCHITECTURE.md", "docs/PROGRESS.md", "docs/CURRENT_TASK.md",
             "docs/knowledge/ONBOARDING.md", "docs/knowledge/LEDGER.md (آخر 15 سطراً)",
             "docs/knowledge/failures (آخر 5)", "docs/knowledge/skills (كلها)", "docs/knowledge/ideas (المفتوحة)"]
    for i, step in enumerate(order, 1):
        print(f"{i}. {step}")
    counts = {k: 0 for k in KINDS}
    entries = list(all_entries())
    for kind, _, _, _ in entries:
        counts[kind] += 1
    print(f"\n=== حالة الذاكرة ===\nفشل: {counts['failure']} | ملاحظات: {counts['note']} | "
          f"أفكار: {counts['idea']} | مهارات: {counts['skill']} | سجل: {len(ledger_lines())}")
    print("\n=== آخر 15 حدثاً ===")
    for l in ledger_lines()[-15:]:
        print(l)
    print("\n=== أحدث الفشل (تعلَّم منه قبل أن تكرره) ===")
    fails = sorted([(m["id"], m["title"], m.get("tags")) for k, _, m, _ in entries if k == "failure"])[-5:]
    for fid, t, tags in fails:
        print(f"{fid} {t}  {tags}")
    print("\n=== أفكار مفتوحة ===")
    for k, p, m, _ in entries:
        if k == "idea" and m.get("status") == "open":
            print(f"{m['id']} {m['title']}")
    print("\n=== المهارات ===")
    for k, p, m, _ in entries:
        if k == "skill":
            print(f"{m['id']} [{m.get('category')}] {m['title']}")
    print("\nبعد عملك: اكتب الدروس في تقرير المهمة، وسجّل ما جربته بـ `new failure/note/idea/skill`، ثم `check`.")


def cmd_check(_):
    errors = []
    seen = {}
    for kind, p, meta, body in all_entries():
        eid = str(meta.get("id", ""))
        rel = p.relative_to(ROOT)
        for key in REQUIRED_META[kind]:
            if key not in meta or meta[key] in ("", []):
                errors.append(f"{rel}: الحقل '{key}' مفقود أو فارغ")
        if eid and not p.name.startswith(eid + "-"):
            errors.append(f"{rel}: اسم الملف يجب أن يبدأ بـ {eid}-")
        if eid in seen:
            errors.append(f"{rel}: المعرّف {eid} مكرر مع {seen[eid]}")
        seen[eid] = rel
        for h in REQUIRED_HEADINGS[kind]:
            if h not in body:
                errors.append(f"{rel}: القسم '{h}' مفقود")
        if kind == "skill" and meta.get("category") and p.parent.name != meta["category"]:
            errors.append(f"{rel}: الفئة في الملف ({meta['category']}) لا تطابق المجلد ({p.parent.name})")
    nums = [int(re.match(r"^- L-(\d{4})", l).group(1)) for l in ledger_lines()]
    if nums != list(range(1, len(nums) + 1)):
        errors.append("LEDGER.md: معرّفات السجل غير متسلسلة أو مكررة")
    if PROGRESS.exists():
        rows = PROGRESS.read_text(encoding="utf-8").splitlines()
        header = next((r for r in rows if "المهمة" in r and "الحالة" in r), None)
        if header:
            cols = [c.strip() for c in header.strip().strip("|").split("|")]
            ti, si = cols.index("المهمة"), cols.index("الحالة")
            for r in rows:
                if not r.startswith("|") or set(r) <= set("|- "):
                    continue
                cells = [c.strip() for c in r.strip().strip("|").split("|")]
                if len(cells) <= max(ti, si) or not re.match(r"^T-\d{3}$", cells[ti]):
                    continue
                if not cells[si].startswith("DONE"):
                    continue
                task = cells[ti]
                report = REPORTS / f"{task}.md"
                if not report.exists():
                    errors.append(f"{task} مكتملة لكن لا يوجد تقرير docs/reports/{task}.md")
                    continue
                text = report.read_text(encoding="utf-8")
                m = re.search(r"## الدروس\n(.*)", text, re.S)
                bullets = [l for l in (m.group(1).splitlines() if m else []) if l.startswith("- ")]
                if not bullets:
                    errors.append(f"{task}: التقرير يجب أن يحتوي قسم '## الدروس' فيه نقطة واحدة على الأقل")
                for ref in set(re.findall(r"\bF-\d{4}\b", text)):
                    if not any(meta.get("id") == ref for _, _, meta, _ in all_entries()):
                        errors.append(f"{task}: يشير إلى {ref} غير موجود في الذاكرة")
    if errors:
        print("فشل الفحص:")
        for e in errors:
            print(" -", e)
        sys.exit(1)
    counts = {k: 0 for k in KINDS}
    for kind, _, _, _ in all_entries():
        counts[kind] += 1
    print(f"OK | فشل {counts['failure']} | ملاحظات {counts['note']} | أفكار {counts['idea']} | "
          f"مهارات {counts['skill']} | سجل {len(nums)}")


def main():
    ap = argparse.ArgumentParser(description="ذاكرة RM")
    sub = ap.add_subparsers(dest="cmd", required=True)
    n = sub.add_parser("new")
    n.add_argument("kind", choices=list(KINDS))
    n.add_argument("--author"); n.add_argument("--title"); n.add_argument("--task")
    n.add_argument("--tags"); n.add_argument("--what"); n.add_argument("--why")
    n.add_argument("--fix"); n.add_argument("--prevent"); n.add_argument("--body")
    n.add_argument("--category"); n.add_argument("--when"); n.add_argument("--steps")
    n.add_argument("--evidence")
    n.set_defaults(fn=cmd_new)
    lg = sub.add_parser("log")
    lg.add_argument("--author"); lg.add_argument("--task"); lg.add_argument("--summary"); lg.add_argument("--ref")
    lg.set_defaults(fn=cmd_log)
    s = sub.add_parser("search"); s.add_argument("tag"); s.set_defaults(fn=cmd_search)
    o = sub.add_parser("onboard"); o.set_defaults(fn=cmd_onboard)
    c = sub.add_parser("check"); c.set_defaults(fn=cmd_check)
    a = ap.parse_args()
    a.fn(a)


if __name__ == "__main__":
    signal.signal(signal.SIGPIPE, signal.SIG_DFL)
    main()
