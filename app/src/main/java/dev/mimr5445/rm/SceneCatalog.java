package dev.mimr5445.rm;

import java.util.Arrays;
import java.util.Collections;
import java.util.List;

/** Stable scene/application identifiers shared with the C++ engine catalog. */
public final class SceneCatalog {
    public static final String EXTRA_SCENE = "dev.mimr5445.rm.extra.SCENE";
    public static final String EXTRA_CATALOG_MODE = "dev.mimr5445.rm.extra.CATALOG_MODE";

    public static final class SceneInfo {
        public final String id;
        public final String englishTitle;
        public final String arabicTitle;
        public final String englishSummary;
        public final String arabicSummary;
        public final boolean engineScene;

        SceneInfo(String id, String englishTitle, String arabicTitle,
                  String englishSummary, String arabicSummary, boolean engineScene) {
            this.id = id;
            this.englishTitle = englishTitle;
            this.arabicTitle = arabicTitle;
            this.englishSummary = englishSummary;
            this.arabicSummary = arabicSummary;
            this.engineScene = engineScene;
        }

        public String title(boolean arabic) {
            return arabic ? arabicTitle : englishTitle;
        }

        public String summary(boolean arabic) {
            return arabic ? arabicSummary : englishSummary;
        }
    }

    private static final List<SceneInfo> ENGINE_SCENES = Collections.unmodifiableList(
        Arrays.asList(
            new SceneInfo("material", "PBR Material Studio", "استوديو خامات PBR",
                "Metallic-roughness materials, image lighting, and shadow inspection.",
                "فحص الخامات والإضاءة والظلال بتقنية PBR.", true),
            new SceneInfo("earth", "Earth Orbit", "مدار الأرض",
                "Procedural planet, atmosphere, and orbit camera controls.",
                "كوكب ومحيط جوي وإضاءة مدارية وتحكم بالكاميرا.", true),
            new SceneInfo("terrain", "Terrain Explorer", "مستكشف التضاريس",
                "Height-field terrain with runtime level-of-detail selection.",
                "تضاريس ثلاثية الأبعاد مع تبديل مستويات التفصيل.", true),
            new SceneInfo("vehicle", "Vehicle Dynamics", "ديناميكية المركبات",
                "Wheeled and tracked vehicle simulation with follow cameras.",
                "محاكاة مركبات بعجلات وجنازير مع كاميرا متابعة.", true),
            new SceneInfo("vfx", "VFX Studio", "استوديو المؤثرات",
                "Particle effects, sequences, quality controls, and GPU fallback.",
                "مؤثرات وجسيمات وتسلسلات مع جودة وبديل GPU.", true)));

    private static final List<SceneInfo> APPLICATIONS = Collections.unmodifiableList(
        Arrays.asList(
            new SceneInfo("frontline", "Frontline Command", "قيادة الجبهة",
                "A complete tactical campaign and skirmish sample built on RM.",
                "حملة تكتيكية ومناوشات كاملة مبنية على محرك RM.", false)));

    private SceneCatalog() {}

    public static List<SceneInfo> engineScenes() {
        return ENGINE_SCENES;
    }

    public static List<SceneInfo> applications() {
        return APPLICATIONS;
    }

    public static SceneInfo find(String id) {
        for (SceneInfo scene : ENGINE_SCENES) {
            if (scene.id.equals(id)) {
                return scene;
            }
        }
        for (SceneInfo application : APPLICATIONS) {
            if (application.id.equals(id)) {
                return application;
            }
        }
        return null;
    }

    public static boolean isValid(String id) {
        return id != null && find(id) != null;
    }
}