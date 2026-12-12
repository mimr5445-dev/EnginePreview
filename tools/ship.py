#!/usr/bin/env python3
"""أتمتة تسليم مهمة مكتملة: commit، push، PR، انتظار CI، ثم دمج تلقائي.

لا يسأل المالك. يفشل دون دمج إذا كانت النتيجة ناقصة أو الشجرة غير نظيفة
بعد commit أو لم تنجح الفحوص. كل مشروع يستخدم git وGitHub CLI يستفيد منه.

الاستخدام:
    python3 tools/ship.py --task T-034 --agent arena-session-f02587e1
"""
import argparse
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import kb  # noqa: E402


def run(args, *, capture=False, check=True):
    proc = subprocess.run(args, cwd=ROOT, text=True,
                          stdout=subprocess.PIPE if capture else None,
                          stderr=subprocess.PIPE if capture else None)
    if check and proc.returncode != 0:
        detail = (proc.stderr or proc.stdout or "").strip() if capture else ""
        raise SystemExit(f"فشل الأمر: {' '.join(args)}\n{detail}")
    return proc


def git(args, *, capture=False, check=True):
    return run(["git", *args], capture=capture, check=check)


def current_branch():
    return git(["branch", "--show-current"], capture=True).stdout.strip()


def default_branch():
    try:
        data = json.loads(kb.PROJECT.read_text(encoding="utf-8"))
        return str(data.get("default_branch") or "main")
    except (OSError, ValueError, TypeError):
        return "main"


def replace_section(text, heading, body):
    start = text.find(heading)
    if start < 0:
        return text.rstrip() + f"\n\n{heading}\n{body.strip()}\n"
    end = text.find("\n## ", start + len(heading))
    if end < 0:
        end = len(text)
    return text[:start] + heading + "\n" + body.strip() + "\n" + text[end:]


def open_pr(branch, tid, title):
    proc = run(["gh", "pr", "list", "--head", branch, "--base", default_branch(),
                "--state", "open", "--json", "number,url"], capture=True)
    prs = json.loads(proc.stdout or "[]")
    if prs:
        return prs[0]
    body = (f"تنفيذ `{tid}` وفق نتيجة المهمة.\n\n"
            f"النتيجة: `docs/knowledge/results/{tid}.md`\n\n"
            "يُدمج تلقائياً بواسطة `tools/ship.py` بعد نجاح الفحوص وCI.")
    url = run(["gh", "pr", "create", "--base", default_branch(), "--head", branch,
               "--title", f"{tid}: {title}", "--body", body], capture=True).stdout.strip()
    number = url.rstrip("/").rsplit("/", 1)[-1]
    return {"number": number, "url": url}


def ship(tid, agent, dry_run=False):
    tasks = kb.get_tasks()
    if tid not in tasks:
        raise SystemExit(f"المهمة {tid} غير موجودة")
    _, meta, _ = tasks[tid]
    if kb.status(meta) != "done":
        raise SystemExit(f"المهمة {tid} حالتها {kb.status(meta)}؛ أكملها أولاً")
    errors = kb.validate_result(tid)
    if errors:
        raise SystemExit("النتيجة غير مكتملة:\n - " + "\n - ".join(errors))

    branch = current_branch()
    if not branch or branch == default_branch():
        raise SystemExit("لا تسليم مباشراً من الفرع الافتراضي؛ استخدم فرع مهمة")
    if dry_run:
        print(f"DRY-RUN: {tid} على {branch}; لن يُنفذ commit/push/PR/merge")
        return

    run([sys.executable, str(ROOT / "tools" / "kb.py"), "check"])

    # مهمة واحدة لكل فرع: يمكن جمع تغييراتها بأمان في commit التسليم.
    dirty = git(["status", "--porcelain"], capture=True).stdout.strip()
    if dirty:
        print("تغييرات ستدخل في التسليم:")
        print(dirty)
        git(["add", "-A"])
        git(["commit", "-m", f"complete({tid}): {meta.get('title', tid)}"])

    code_version = kb.development_version(tid)
    git(["push", "-u", "origin", "HEAD"])
    pr = open_pr(branch, tid, str(meta.get("title", tid)))

    result_path = kb.result_path(tid)
    text = result_path.read_text(encoding="utf-8")
    delivery = (f"- إصدار التطوير: `{code_version}`\n"
                f"- الفرع: `{branch}`\n"
                f"- PR: {pr['url']}\n"
                "- الدمج: تلقائي عبر `tools/ship.py` بعد نجاح `kb.py check` وCI؛ "
                "لا يُسأل المالك عن كل مهمة.")
    updated = replace_section(text, "## الإصدار والتسليم", delivery)
    if updated != text:
        result_path.write_text(updated, encoding="utf-8")
    kb.ledger_add("ship", tid, tid, agent,
                  f"تجهيز دمج تلقائي PR {pr['url']} بعد نجاح الفحوص")
    kb.write_board()
    run([sys.executable, str(ROOT / "tools" / "kb.py"), "check"])
    git(["add", "--", "docs/knowledge", "docs/PROGRESS.md"])
    if git(["diff", "--cached", "--quiet"], check=False).returncode != 0:
        git(["commit", "-m", f"docs({tid}): record delivery and auto-merge"])
        git(["push", "-u", "origin", "HEAD"])

    print(f"ينتظر نجاح CI على {pr['url']} ثم يدمج تلقائياً...")
    checks = run(["gh", "pr", "checks", str(pr["number"]), "--watch", "--interval", "20"],
                 check=False)
    if checks.returncode != 0:
        raise SystemExit(f"CI لم ينجح؛ لم يُدمج {pr['url']}. راجع checks وأصلح ثم أعد ship.")

    # لا --auto: ننتظر نجاح checks ثم ننفذ الدمج صراحة برقم PR.
    run(["gh", "pr", "merge", str(pr["number"]), "--merge"])
    view = run(["gh", "pr", "view", str(pr["number"]), "--json", "state,mergedAt,mergeCommit,url"],
               capture=True)
    print(view.stdout.strip())
    print(f"اكتمل التسليم والدمج التلقائي للمهمة {tid}.")


def main():
    ap = argparse.ArgumentParser(description="تسليم ودمج مهمة مكتملة تلقائياً")
    ap.add_argument("--task", required=True)
    ap.add_argument("--agent", required=True)
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()
    kb.need(args.agent, "agent")
    ship(args.task, args.agent, args.dry_run)


if __name__ == "__main__":
    main()
