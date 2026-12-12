# لوحة التقدم (مُولَّدة من docs/knowledge/tasks)

| المهمة | الاسم | الحالة | الأولوية | يعتمد على | المستلم | النتيجة |
|---|---|---|---|---|---|---|
| M-01 | نقل منطق اللعبة إلى samples | done | 2 | - | arena-session-f02587e1 | docs/knowledge/results/M-01.md |
| M-02 | نقل WarGame إلى samples/android | done | 2 | M-01 | arena-session-f02587e1 | docs/knowledge/results/M-02.md |
| M-03 | تقسيم AndroidApp.cpp | done | 2 | M-02 | arena-session-f02587e1 | docs/knowledge/results/M-03.md |
| M-04 | تقسيم VulkanRenderer.cpp | done | 3 | - | arena-session-f02587e1 | docs/knowledge/results/M-04.md |
| M-05 | ترجمة الشيدرات داخل البناء | done | 3 | M-04 | arena-session-f02587e1 | docs/knowledge/results/M-05.md |
| M-06 | فحص الطبقات في CI | done | 2 | M-01, M-02 | arena-session-f02587e1 | docs/knowledge/results/M-06.md |
| M-07 | توحيد الهوية RM في الشيفرة | done | 3 | T-003 | arena-session-f02587e1 | docs/knowledge/results/M-07.md |
| T-000 | خط البناء والاختبارات | done | 1 | - | arena-ai-coding-agent | docs/knowledge/results/T-000.md |
| T-001 | التحقق على الجهاز | blocked | 1 | - | - | docs/knowledge/results/T-001.md |
| T-002 | جرد النواقص الفعلية | done | 1 | T-000 | arena-ai-coding-agent | docs/knowledge/results/T-002.md |
| T-003 | قرار الهوية: الاسم RM | done | 2 | T-002 | claude-owner-session | docs/knowledge/results/T-003.md |
| T-004 | توقيع ثابت ونشر Release | blocked | 3 | T-011 | - | docs/knowledge/results/T-004.md |
| T-011 | شاشة تشخيص داخل التطبيق | done | 1 | M-03 | arena-session-f02587e1 | docs/knowledge/results/T-011.md |
| T-033 | استبدال المنظومة بالإصدار المحدّث من files (1).zip | done | 1 | - | arena-session-f02587e1 | docs/knowledge/results/T-033.md |
| T-034 | أتمتة الاستلام والتسليم والدمج بين الوكلاء | done | 1 | - | arena-session-f02587e1 | docs/knowledge/results/T-034.md |
| T-035 | بناء تطبيق RM Engine كامل | in_progress | 1 | M-07 | arena-session-f02587e1 | docs/knowledge/results/T-035.md |
