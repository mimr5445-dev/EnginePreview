---
id: T-035
title: بناء تطبيق RM Engine كامل
status: done
phase: 1
priority: 1
depends_on: [M-07]
relates_to: [T-011, T-001]
claimed_by: arena-session-f02587e1
claimed_at: 2026-12-12T04:18:30Z
lease_hours: 24
blocked_reason: 
result: docs/knowledge/results/T-035.md
tags: [engine, android, application]
created: 2026-12-12
author: arena-session-f02587e1
done_at: 2026-12-12T04:35:16Z
dev_version: 0.1.0+T-035.eac8929
---

## الهدف
تحويل تطبيق Android من معاينة ومشاهد تجريبية إلى تطبيق محرك RM متكامل بواجهة رئيسية وإدارة مشاهد وعارض Vulkan وإعدادات وتشخيص ودورة حياة كاملة.

## معيار القبول
يعمل التطبيق كتطبيق RM مستقل لا كمعاينة: واجهة رئيسية عربية/إنجليزية واضحة، تشغيل المشاهد وإدارة الكاميرا، إعدادات محفوظة، شاشة تشخيص، لا نصوص Preview، اختبارات host وCI ناجحة وAPK يُبنى.

## خارج النطاق
التحقق على هاتف فعلي وقياسات Adreno/Mali، توقيع النشر النهائي D-002، ومحتوى لعبة جديد.
