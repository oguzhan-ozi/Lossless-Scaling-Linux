#include "core/i18n.hpp"

#include <QLocale>
#include <array>
#include <string>
#include <unordered_map>

namespace ls {

namespace {
Lang g_lang = Lang::En;

using Entry = std::array<const char*, 9>; // En, Tr, Fr, Es, Pt, De, Zh, Ja, Hi

const std::unordered_map<std::string, Entry>& dict() {
    static const std::unordered_map<std::string, Entry> m = {
        {"GameProfiles", {
            "Game Profiles", "Oyun Profilleri", "Profils de jeu", "Perfiles de juego",
            "Perfis de jogo", "Spielprofile", "游戏配置文件", "ゲームプロファイル", "गेम प्रोफ़ाइल"
        }},
        {"ProfileHeader", {
            "Profile: \"%1\"", "Profil: \"%1\"", "Profil : \"%1\"", "Perfil: \"%1\"",
            "Perfil: \"%1\"", "Profil: \"%1\"", "配置文件：“%1”", "プロファイル: \"%1\"", "प्रोफ़ाइल: \"%1\""
        }},
        {"Scale", {
            "Scale", "Ölçekle", "Mettre à l'échelle", "Escalar",
            "Escalar", "Skalieren", "缩放", "スケール", "स्केल करें"
        }},
        {"Unscale", {
            "Unscale", "Geri Al", "Arrêter", "Detener",
            "Parar", "Stoppen", "停止缩放", "解除", "बंद करें"
        }},
        {"Manual", {
            "Manual", "Kılavuz", "Manuel", "Manual",
            "Manual", "Handbuch", "使用手册", "マニュアル", "मैनुअल"
        }},
        {"Settings", {
            "Settings", "Ayarlar", "Paramètres", "Ajustes",
            "Configurações", "Einstellungen", "设置", "設定", "सेटिंग्स"
        }},
        {"On", {
            "On", "Açık", "Activé", "Activado",
            "Ligado", "Ein", "开", "オン", "चालू"
        }},
        {"Off", {
            "Off", "Kapalı", "Désactivé", "Desactivado",
            "Desligado", "Aus", "关", "オフ", "बंद"
        }},
        {"Auto", {
            "Auto", "Otomatik", "Auto", "Auto",
            "Auto", "Auto", "自动", "自動", "ऑटो"
        }},
        {"Custom", {
            "Custom", "Özel", "Personnalisé", "Personalizado",
            "Personalizado", "Benutzerdefiniert", "自定义", "カスタム", "कस्टम"
        }},

        {"FrameGeneration", {
            "Frame Generation", "Kare Oluşturucu", "Génération d'images", "Generación de fotogramas",
            "Geração de quadros", "Frame-Generierung", "帧生成", "フレーム生成", "फ़्रेम जनरेशन"
        }},
        {"Type", {
            "Type", "Tür", "Type", "Tipo",
            "Tipo", "Typ", "类型", "タイプ", "प्रकार"
        }},
        {"Mode", {
            "Mode", "Mod", "Mode", "Modo",
            "Modo", "Modus", "模式", "モード", "मोड"
        }},
        {"Fixed", {
            "Fixed", "Sabit", "Fixe", "Fijo",
            "Fixo", "Fest", "固定", "固定", "स्थिर"
        }},
        {"Adaptive", {
            "Adaptive", "Uyarlanabilir", "Adaptatif", "Adaptativo",
            "Adaptativo", "Adaptiv", "自适应", "アダプティブ", "अडैप्टिव"
        }},
        {"Multiplier", {
            "Multiplier", "Çarpan", "Multiplicateur", "Multiplicador",
            "Multiplicador", "Multiplikator", "倍率", "倍率", "गुणक"
        }},
        {"Target", {
            "Target", "Hedef", "Cible", "Objetivo",
            "Alvo", "Ziel", "目标帧率", "目標FPS", "लक्ष्य FPS"
        }},
        {"FlowScale", {
            "Flow scale", "Akış ölçeği", "Échelle de flux", "Escala de flujo",
            "Escala de fluxo", "Flow-Skalierung", "光流比例", "フロースケール", "फ़्लो स्केल"
        }},
        {"Performance", {
            "Performance", "Performans", "Performance", "Rendimiento",
            "Desempenho", "Leistung", "性能模式", "パフォーマンス", "परफॉर्मेंस"
        }},

        {"Scaling", {
            "Scaling", "Ölçekleme", "Mise à l'échelle", "Escalado",
            "Dimensionamento", "Skalierung", "缩放", "スケーリング", "स्केलिंग"
        }},
        {"AspectRatio", {
            "Aspect ratio", "En boy oranı", "Proportions", "Relación de aspecto",
            "Proporção", "Seitenverhältnis", "保持宽高比", "アスペクト比", "आस्पेक्ट रेशियो"
        }},
        {"Fullscreen", {
            "Fullscreen", "Tam ekran", "Plein écran", "Pantalla completa",
            "Tela cheia", "Vollbild", "全屏", "フルスクリーン", "फ़ुलस्क्रीन"
        }},
        {"Factor", {
            "Factor", "Çarpan", "Facteur", "Factor",
            "Fator", "Faktor", "缩放系数", "倍率", "फ़ैक्टर"
        }},
        {"Sharpness", {
            "Sharpness", "Keskinlik", "Netteté", "Nitidez",
            "Nitidez", "Schärfe", "锐度", "シャープネス", "शार्पनेस"
        }},
        {"OptimizedVersion", {
            "Optimized version", "Hafifletilmiş sürüm", "Version optimisée", "Versión optimizada",
            "Versão otimizada", "Optimierte Version", "优化版本", "最適化版", "ऑप्टिमाइज़्ड वर्ज़न"
        }},
        {"Size", {
            "Size", "Boyut", "Taille", "Tamaño",
            "Tamanho", "Größe", "大小", "サイズ", "आकार"
        }},

        {"Capture", {
            "Capture", "Yakala", "Capture", "Captura",
            "Captura", "Aufnahme", "捕获", "キャプチャ", "कैप्चर"
        }},
        {"CaptureAPI", {
            "Capture API", "Yakalama API", "API de capture", "API de captura",
            "API de captura", "Aufnahme-API", "捕获 API", "キャプチャ API", "कैप्चर API"
        }},
        {"QueueTarget", {
            "Queue target", "Hedef kuyruğu", "File cible", "Cola objetivo",
            "Fila alvo", "Warteschlangenziel", "队列目标", "キュー目標", "क्यू लक्ष्य"
        }},

        {"Rendering", {
            "Rendering", "İşleyici", "Rendu", "Renderizado",
            "Renderização", "Rendering", "渲染", "レンダリング", "रेंडरिंग"
        }},
        {"SyncMode", {
            "Sync mode", "Eşitleme modu", "Mode de sync", "Modo de sincronización",
            "Modo de sincronização", "Sync-Modus", "同步模式", "同期モード", "सिंक मोड"
        }},
        {"SyncDefault", {
            "Default", "Varsayılan", "Par défaut", "Predeterminado",
            "Padrão", "Standard", "默认", "デフォルト", "डिफ़ॉल्ट"
        }},
        {"SyncOff", {
            "Off (Allow tearing)", "Kapalı (Yırtılmaya izin ver)", "Désactivé (Tearing autorisé)",
            "Desactivado (Permitir tearing)", "Desligado (Permitir tearing)", "Aus (Tearing erlauben)",
            "关闭（允许撕裂）", "オフ（ティアリング許可）", "बंद (टियरिंग अनुमति)"
        }},
        {"SyncVsync", {
            "Vsync", "Vsync", "Vsync", "Vsync",
            "Vsync", "Vsync", "垂直同步", "Vsync", "Vsync"
        }},
        {"SyncVsync2", {
            "Vsync ½", "Vsync ½", "Vsync ½", "Vsync ½",
            "Vsync ½", "Vsync ½", "垂直同步 ½", "Vsync ½", "Vsync ½"
        }},
        {"SyncVsync3", {
            "Vsync ⅓", "Vsync ⅓", "Vsync ⅓", "Vsync ⅓",
            "Vsync ⅓", "Vsync ⅓", "垂直同步 ⅓", "Vsync ⅓", "Vsync ⅓"
        }},
        {"DrawFps", {
            "Draw FPS", "FPS göstergesi", "Afficher les FPS", "Mostrar FPS",
            "Mostrar FPS", "FPS anzeigen", "显示 FPS", "FPS を表示", "FPS दिखाएं"
        }},

        {"Cursor", {
            "Cursor", "İmleç", "Curseur", "Cursor",
            "Cursor", "Mauszeiger", "光标", "カーソル", "कर्सर"
        }},
        {"HideCursor", {
            "Hide cursor", "İmleci gizle", "Masquer le curseur", "Ocultar cursor",
            "Ocultar cursor", "Zeiger ausblenden", "隐藏光标", "カーソルを隠す", "कर्सर छुपाएं"
        }},
        {"ScaleCursor", {
            "Scale cursor", "İmleci ölçekle", "Mettre à l'échelle le curseur", "Escalar cursor",
            "Escalar cursor", "Zeiger skalieren", "缩放光标", "カーソルを拡大", "कर्सर स्केल करें"
        }},

        {"GpuDisplay", {
            "GPU & Display", "GPU & Ekran", "GPU et Affichage", "GPU y Pantalla",
            "GPU e Tela", "GPU & Anzeige", "GPU 与显示器", "GPU とディスプレイ", "GPU और डिस्प्ले"
        }},
        {"PreferredGpu", {
            "Preferred GPU", "Kullanılan GPU", "GPU préféré", "GPU preferida",
            "GPU preferida", "Bevorzugte GPU", "首选 GPU", "優先 GPU", "पसंदीदा GPU"
        }},
        {"OutputDisplay", {
            "Output display", "Çıkış ekranı", "Écran de sortie", "Pantalla de salida",
            "Tela de saída", "Ausgabeanzeige", "输出显示器", "出力ディスプレイ", "आउटपुट डिस्प्ले"
        }},

        {"CropInput", {
            "Crop Input", "Görüntüyü Kırp", "Rogner l'entrée", "Recortar entrada",
            "Recortar entrada", "Eingang zuschneiden", "裁剪输入", "入力の切り抜き", "इनपुट क्रॉप करें"
        }},

        {"NewProfile", {
            "New Profile", "Yeni Profil", "Nouveau profil", "Nuevo perfil",
            "Novo perfil", "Neues Profil", "新建配置文件", "新しいプロファイル", "नई प्रोफ़ाइल"
        }},
        {"EditProfile", {
            "Edit Profile", "Profili Düzenle", "Modifier le profil", "Editar perfil",
            "Editar perfil", "Profil bearbeiten", "编辑配置文件", "プロファイルを編集", "प्रोफ़ाइल संपादित करें"
        }},
        {"Title", {
            "Title", "Başlık", "Titre", "Título",
            "Título", "Titel", "名称", "タイトル", "शीर्षक"
        }},
        {"Filters", {
            "Filters", "Filtreler", "Filtres", "Filtros",
            "Filtros", "Filter", "过滤器", "フィルター", "फ़िल्टर"
        }},
        {"AutoScale", {
            "Auto scale", "Otomatik ölçekle", "Mise à l'échelle auto", "Auto-escalar",
            "Escala automática", "Automatisch skalieren", "自动缩放", "自動スケール", "ऑटो स्केल"
        }},
        {"Delay", {
            "Delay", "Gecikme", "Délai", "Retraso",
            "Atraso", "Verzögerung", "延迟", "遅延", "विलंब"
        }},
        {"Add", {
            "Add", "Ekle", "Ajouter", "Añadir",
            "Adicionar", "Hinzufügen", "添加", "追加", "जोड़ें"
        }},
        {"Save", {
            "Save", "Kaydet", "Enregistrer", "Guardar",
            "Salvar", "Speichern", "保存", "保存", "सहेजें"
        }},
        {"Cancel", {
            "Cancel", "İptal", "Annuler", "Cancelar",
            "Cancelar", "Abbrechen", "取消", "キャンセル", "रद्द करें"
        }},
        {"RemoveConfirm", {
            "Are you sure you want to remove \"%1\" profile?",
            "\"%1\" profilini kaldırmak istediğinizden emin misiniz?",
            "Voulez-vous vraiment supprimer le profil \"%1\" ?",
            "¿Seguro que deseas eliminar el perfil \"%1\"?",
            "Tem certeza de que deseja remover o perfil \"%1\"?",
            "Möchten Sie das Profil \"%1\" wirklich entfernen?",
            "确定要删除配置文件“%1”吗？",
            "プロファイル \"%1\" を削除してもよろしいですか？",
            "क्या आप वाकई \"%1\" प्रोफ़ाइल हटाना चाहते हैं?"
        }},

        {"SettingsInterface", {
            "Interface", "Arayüz", "Interface", "Interfaz",
            "Interface", "Oberfläche", "界面", "インターフェース", "इंटरफ़ेस"
        }},
        {"SettingsBehavior", {
            "Behavior", "Davranış", "Comportement", "Comportamiento",
            "Comportamento", "Verhalten", "行为", "動作", "व्यवहार"
        }},
        {"ScaleHotkey", {
            "Scale hotkey", "Ölçekleme kısayolu", "Raccourci d'échelle", "Atajo de escalado",
            "Atalho de escala", "Skalierungs-Hotkey", "缩放快捷键", "スケールホットキー", "स्केल हॉटकी"
        }},
        {"Language", {
            "Language", "Dil", "Langue", "Idioma",
            "Idioma", "Sprache", "语言", "言語", "भाषा"
        }},
        {"LanguageSystem", {
            "System", "Sistem", "Système", "Sistema",
            "Sistema", "System", "跟随系统", "システム", "सिस्टम"
        }},
        {"Theme", {
            "Theme", "Tema", "Thème", "Tema",
            "Tema", "Design", "主题", "テーマ", "थीम"
        }},
        {"ThemeDark", {
            "Dark", "Koyu", "Sombre", "Oscuro",
            "Escuro", "Dunkel", "深色", "ダーク", "डार्क"
        }},
        {"ThemeLight", {
            "Light", "Açık", "Clair", "Claro",
            "Claro", "Hell", "浅色", "ライト", "लाइट"
        }},
        {"MinimizeToTray", {
            "Minimize to tray", "Sistem tepsisine küçült", "Réduire dans la barre", "Minimizar a la bandeja",
            "Minimizar para a bandeja", "In Tray minimieren", "最小化到托盘", "トレイに最小化", "ट्रे में छोटा करें"
        }},
        {"CloseToTray", {
            "Close to tray", "Sistem tepsisine kapat", "Fermer dans la barre", "Cerrar en la bandeja",
            "Fechar para a bandeja", "In Tray schließen", "关闭到托盘", "トレイに格納", "ट्रे में बंद करें"
        }},
        {"StartAtStartup", {
            "Start at startup", "Sistem başlangıcında başlat", "Lancer au démarrage", "Iniciar con el sistema",
            "Iniciar com o sistema", "Beim Systemstart starten", "开机自启动", "起動時に開始", "स्टार्टअप पर चलाएं"
        }},
        {"LosslessDll", {
            "Lossless.dll path", "Lossless.dll yolu", "Chemin de Lossless.dll", "Ruta de Lossless.dll",
            "Caminho do Lossless.dll", "Lossless.dll-Pfad", "Lossless.dll 路径", "Lossless.dll のパス", "Lossless.dll पथ"
        }},
        {"AllowFp16", {
            "Allow FP16 acceleration", "FP16 hızlandırmaya izin ver", "Autoriser l'accélération FP16",
            "Permitir aceleración FP16", "Permitir aceleração FP16", "FP16-Beschleunigung erlauben",
            "启用 FP16 加速", "FP16 アクセラレーションを有効化", "FP16 त्वरण सक्षम करें"
        }},
        {"Browse", {
            "Browse", "Gözat", "Parcourir", "Examinar",
            "Procurar", "Durchsuchen", "浏览", "参照", "ब्राउज़ करें"
        }},
        {"SyncLsfgVk", {
            "Sync to lsfg-vk conf.toml", "lsfg-vk conf.toml ile eşitle", "Synchroniser avec lsfg-vk conf.toml",
            "Sincronizar con lsfg-vk conf.toml", "Sincronizar com lsfg-vk conf.toml", "Mit lsfg-vk conf.toml synchronisieren",
            "同步到 lsfg-vk conf.toml", "lsfg-vk conf.toml に同期", "lsfg-vk conf.toml से सिंक करें"
        }},
        {"About", {
            "About", "Hakkında", "À propos", "Acerca de",
            "Sobre", "Über", "关于", "このアプリについて", "के बारे में"
        }},
        {"AboutDesc", {
            "Native Linux Vulkan Frame Generation (LSFG 3.1) and Upscaling client.",
            "Linux için yerel Vulkan Kare Oluşturucu (LSFG 3.1) ve Ölçekleme uygulaması.",
            "Client natif Linux Vulkan de génération d'images (LSFG 3.1) et de mise à l'échelle.",
            "Cliente nativo de Linux Vulkan para generación de fotogramas (LSFG 3.1) y escalado.",
            "Cliente nativo Linux Vulkan de geração de quadros (LSFG 3.1) e upscaling.",
            "Nativer Linux-Vulkan-Client für Frame-Generierung (LSFG 3.1) und Upscaling.",
            "面向 Linux 的原生 Vulkan 帧生成（LSFG 3.1）与超分辨率缩放应用。",
            "Linux 向けネイティブ Vulkan フレーム生成（LSFG 3.1）＆アップスケーリングアプリ。",
            "Linux के लिए नेटिव Vulkan फ़्रेम जनरेशन (LSFG 3.1) और अपस्केलिंग ऐप।"
        }},
        {"Developer", {
            "Developer", "Geliştirici", "Développeur", "Desarrollador",
            "Desenvolvedor", "Entwickler", "开发者", "開発者", "डेवलपर"
        }},
        {"Show", {
            "Show", "Göster", "Afficher", "Mostrar",
            "Mostrar", "Anzeigen", "显示", "表示", "दिखाएं"
        }},
        {"HelperInstall", {
            "Install window position helper", "Pencere konumu yardımcısını kur", "Installer l'assistant de position des fenêtres", "Instalar el asistente de posición de ventanas",
            "Instalar o assistente de posição de janelas", "Fensterpositions-Helfer installieren", "安装窗口位置助手", "ウィンドウ位置ヘルパーをインストール", "विंडो स्थिति सहायक इंस्टॉल करें"
        }},
        {"HelperConfirm", {
            "GNOME does not tell apps where windows are. A small GNOME extension lets frames be drawn exactly over smaller windows and keeps their menus visible. Install it? It starts after you log out and back in.",
            "GNOME, pencerelerin yerini uygulamalara bildirmez. Küçük bir GNOME eklentisi sayesinde kareler küçük pencerelerin tam üzerine çizilir ve menüler görünür kalır. Kurulsun mu? Oturumu kapatıp açtıktan sonra çalışır.",
            "GNOME n'indique pas aux applications où sont les fenêtres. Une petite extension GNOME permet de dessiner les images exactement sur les petites fenêtres et garde leurs menus visibles. L'installer ? Elle démarre après une reconnexion.",
            "GNOME no indica a las aplicaciones dónde están las ventanas. Una pequeña extensión de GNOME permite dibujar los fotogramas justo sobre las ventanas pequeñas y mantiene visibles sus menús. ¿Instalarla? Se activa al volver a iniciar sesión.",
            "O GNOME não informa aos aplicativos onde estão as janelas. Uma pequena extensão do GNOME permite desenhar os quadros exatamente sobre janelas menores e mantém os menus visíveis. Instalar? Ela inicia após sair e entrar novamente na sessão.",
            "GNOME teilt Apps nicht mit, wo Fenster liegen. Mit einer kleinen GNOME-Erweiterung werden Bilder genau über kleineren Fenstern gezeichnet, und Menüs bleiben sichtbar. Installieren? Sie startet nach dem Ab- und Anmelden.",
            "GNOME 不会告知应用窗口的位置。安装一个小型 GNOME 扩展后，帧可以准确绘制在较小的窗口上，菜单也保持可见。要安装吗？注销并重新登录后生效。",
            "GNOME はウィンドウの位置をアプリに知らせません。小さな GNOME 拡張機能を使うと、小さいウィンドウの上に正確にフレームを描画でき、メニューも隠れません。インストールしますか？再ログイン後に有効になります。",
            "GNOME ऐप्स को विंडो की स्थिति नहीं बताता। एक छोटा GNOME एक्सटेंशन फ़्रेम को छोटी विंडो के ठीक ऊपर दिखाता है और मेनू दिखते रहते हैं। इंस्टॉल करें? यह लॉग आउट करके दोबारा लॉग इन करने पर शुरू होगा।"
        }},
        {"HelperRelogin", {
            "Log out and back in to start the window helper", "Pencere yardımcısı için oturumu kapatıp açın", "Reconnectez-vous pour activer l'assistant", "Vuelva a iniciar sesión para activar el asistente",
            "Entre novamente na sessão para ativar o assistente", "Für den Fensterhelfer neu anmelden", "注销并重新登录以启用窗口助手", "再ログインするとヘルパーが有効になります", "सहायक शुरू करने के लिए दोबारा लॉग इन करें"
        }},
        {"WindowNotFound", {
            "Could not find where the window is on the screen. Try again, or install the window position helper.",
            "Pencerenin ekrandaki yeri bulunamadı. Yeniden deneyin ya da pencere konumu yardımcısını kurun.",
            "Impossible de trouver la fenêtre à l'écran. Réessayez ou installez l'assistant de position des fenêtres.",
            "No se encontró la ventana en la pantalla. Inténtelo de nuevo o instale el asistente de posición de ventanas.",
            "Não foi possível encontrar a janela na tela. Tente novamente ou instale o assistente de posição de janelas.",
            "Das Fenster wurde auf dem Bildschirm nicht gefunden. Erneut versuchen oder den Fensterpositions-Helfer installieren.",
            "找不到窗口在屏幕上的位置。请重试，或安装窗口位置助手。",
            "画面上のウィンドウの位置が見つかりません。もう一度試すか、ウィンドウ位置ヘルパーをインストールしてください。",
            "स्क्रीन पर विंडो की जगह नहीं मिली। फिर कोशिश करें या विंडो स्थिति सहायक इंस्टॉल करें।"
        }},
        {"HelperFailed", {
            "Could not install the window helper", "Pencere yardımcısı kurulamadı", "Impossible d'installer l'assistant", "No se pudo instalar el asistente",
            "Não foi possível instalar o assistente", "Fensterhelfer konnte nicht installiert werden", "无法安装窗口助手", "ヘルパーをインストールできませんでした", "सहायक इंस्टॉल नहीं हो सका"
        }},
        {"CheckUpdates", {
            "Check for updates at startup", "Açılışta güncellemeleri denetle", "Rechercher les mises à jour au démarrage", "Buscar actualizaciones al iniciar",
            "Verificar atualizações ao iniciar", "Beim Start nach Updates suchen", "启动时检查更新", "起動時に更新を確認", "शुरू होने पर अपडेट जाँचें"
        }},
        {"UpdateAvailable", {
            "Version %1 is available", "Yeni sürüm var: %1", "La version %1 est disponible", "La versión %1 está disponible",
            "A versão %1 está disponível", "Version %1 ist verfügbar", "新版本 %1 可用", "バージョン %1 が利用可能です", "संस्करण %1 उपलब्ध है"
        }},
        {"StartFailed", {
            "Could not start: %1", "Başlatılamadı: %1", "Échec du démarrage : %1", "No se pudo iniciar: %1",
            "Não foi possível iniciar: %1", "Start fehlgeschlagen: %1", "启动失败：%1", "開始できませんでした: %1", "शुरू नहीं हो सका: %1"
        }},
        {"SessionError", {
            "Scaling stopped: %1", "Ölçekleme durdu: %1", "Mise à l'échelle arrêtée : %1", "Escalado detenido: %1",
            "Escala interrompida: %1", "Skalierung beendet: %1", "缩放已停止：%1", "スケーリングが停止しました: %1", "स्केलिंग रुक गई: %1"
        }},
        {"AutoScaleHint", {
            "Starts when the focused window's title, class or process contains a filter. X11/XWayland windows only (most Proton games).",
            "Odaktaki pencerenin başlığı, sınıfı veya işlem adı bir filtreyi içerdiğinde başlar. Yalnızca X11/XWayland pencereleri (çoğu Proton oyunu).",
            "Démarre quand le titre, la classe ou le processus de la fenêtre active contient un filtre. Fenêtres X11/XWayland uniquement (la plupart des jeux Proton).",
            "Se inicia cuando el título, la clase o el proceso de la ventana activa contiene un filtro. Solo ventanas X11/XWayland (la mayoría de juegos Proton).",
            "Inicia quando o título, a classe ou o processo da janela ativa contém um filtro. Apenas janelas X11/XWayland (a maioria dos jogos Proton).",
            "Startet, wenn Titel, Klasse oder Prozess des aktiven Fensters einen Filter enthält. Nur X11/XWayland-Fenster (die meisten Proton-Spiele).",
            "当活动窗口的标题、类名或进程名包含过滤器时启动。仅支持 X11/XWayland 窗口（大多数 Proton 游戏）。",
            "アクティブウィンドウのタイトル、クラス、プロセス名がフィルターを含むと開始します。X11/XWayland ウィンドウのみ（ほとんどの Proton ゲーム）。",
            "जब सक्रिय विंडो के शीर्षक, क्लास या प्रोसेस में फ़िल्टर हो तब शुरू होता है। केवल X11/XWayland विंडो (अधिकांश Proton गेम)।"
        }},
        {"Exit", {
            "Exit", "Çıkış", "Quitter", "Salir",
            "Sair", "Beenden", "退出", "終了", "बाहर निकलें"
        }},

        {"StatusReady", {
            "Ready  •  Hotkey: %1  •  Shaders: %2",
            "Hazır  •  Kısayol: %1  •  Shaderlar: %2",
            "Prêt  •  Raccourci : %1  •  Shaders : %2",
            "Listo  •  Atajo: %1  •  Shaders: %2",
            "Pronto  •  Atalho: %1  •  Shaders: %2",
            "Bereit  •  Hotkey: %1  •  Shader: %2",
            "就绪  •  快捷键：%1  •  着色器：%2",
            "準備完了  •  ホットキー: %1  •  シェーダー: %2",
            "तैयार  •  हॉटकी: %1  •  शेडर: %2"
        }},
        {"StatusCountdown", {
            "Scaling active window in %1s (click Scale again to cancel)",
            "Aktif pencere %1 sn içinde ölçeklenecek (iptal için tekrar Ölçekle'ye basın)",
            "Mise à l'échelle de la fenêtre active dans %1s (cliquez à nouveau pour annuler)",
            "Escalando ventana activa en %1s (haz clic de nuevo para cancelar)",
            "Escalando janela ativa em %1s (clique novamente para cancelar)",
            "Aktives Fenster wird in %1s skaliert (erneut klicken zum Abbrechen)",
            "%1 秒后开始缩放当前窗口（再次点击取消）",
            "%1秒後にアクティブウィンドウをスケールします（再クリックでキャンセル）",
            "%1 सेकंड में सक्रिय विंडो स्केल होगी (रद्द करने के लिए फिर क्लिक करें)"
        }},
        {"StatusScaling", {
            "Scaling active (%1)  •  Press %2 or click Unscale to stop",
            "Ölçekleme aktif (%1)  •  Durdurmak için %2 veya Geri Al'a basın",
            "Mise à l'échelle active (%1)  •  Appuyez sur %2 ou Arrêter",
            "Escalado activo (%1)  •  Pulsa %2 o Detener para parar",
            "Escala ativa (%1)  •  Pressione %2 ou Parar para encerrar",
            "Skalierung aktiv (%1)  •  %2 drücken oder Stoppen klicken",
            "缩放运行中 (%1)  •  按 %2 或点击停止缩放",
            "スケール稼働中 (%1)  •  %2 または解除で停止",
            "स्केलिंग सक्रिय (%1)  •  रोकने के लिए %2 दबाएं या बंद करें क्लिक करें"
        }},
        {"ManualTitle", {
            "Manual", "Kılavuz", "Manuel", "Manual",
            "Manual", "Handbuch", "使用手册", "マニュアル", "मैनुअल"
        }},
        {"ManualBody", {
            "Run your game, browser, or video player in windowed or borderless fullscreen mode.\n\n"
            "• Click the blue \"Scale\" button to start a 5-second countdown, then switch to your target window — no manual window picker needed.\n"
            "• Or press Ctrl+Alt+S anytime inside a game or video to immediately toggle Frame Generation + Scaling without any countdown.\n"
            "• Built-in preset profiles: Default, Film (24 FPS), Video (YouTube), and Gaming (Performance).\n"
            "• Frame Generation (LSFG 3.1) loads the native SPIR-V compute shaders directly from your local Lossless.dll.",

            "Oyununuzu, tarayıcınızı veya video oynatıcınızı pencereli ya da kenarlıksız tam ekran modunda çalıştırın.\n\n"
            "• Pencere seçmeye gerek kalmadan mavi \"Ölçekle\" tuşuna basıp 5 saniye geri sayım içinde hedef pencerenize geçin.\n"
            "• Veya doğrudan oyun/video içindeyken Ctrl+Alt+S kısayoluna basarak geri sayım olmadan Kare Oluşturucu + Ölçeklemeyi anında açıp kapatın.\n"
            "• Hazır profiller: Default, Film (24 FPS), Video (YouTube) ve Oyun (Performans).\n"
            "• Kare Oluşturucu (LSFG 3.1), yerel Lossless.dll dosyanızdaki SPIR-V hesaplama shaderlarını doğrudan kullanır.",

            "Lancez votre jeu, navigateur ou lecteur vidéo en mode fenêtré ou plein écran sans bordure.\n\n"
            "• Cliquez sur le bouton bleu « Mettre à l'échelle » pour un compte à rebours de 5 secondes, puis passez sur votre fenêtre cible.\n"
            "• Ou appuyez sur Ctrl+Alt+S à tout moment pour activer/désactiver immédiatement la génération d'images sans compte à rebours.\n"
            "• Profils intégrés : Default, Film (24 FPS), Video (YouTube) et Oyun (Performans).\n"
            "• La génération d'images (LSFG 3.1) charge directement les shaders SPIR-V natifs depuis votre Lossless.dll local.",

            "Ejecuta tu juego, navegador o reproductor de vídeo en modo ventana o pantalla completa sin bordes.\n\n"
            "• Haz clic en el botón azul «Escalar» para iniciar una cuenta atrás de 5 segundos y cambia a tu ventana objetivo.\n"
            "• O pulsa Ctrl+Alt+S en cualquier momento para activar o desactivar al instante la generación de fotogramas.\n"
            "• Perfiles integrados: Default, Film (24 FPS), Video (YouTube) y Oyun (Performans).\n"
            "• LSFG 3.1 carga directamente los shaders SPIR-V nativos desde tu archivo local Lossless.dll.",

            "Execute seu jogo, navegador ou reprodutor de vídeo em modo janela ou tela cheia sem bordas.\n\n"
            "• Clique no botão azul «Escalar» para iniciar uma contagem de 5 segundos e alterne para a janela desejada.\n"
            "• Ou pressione Ctrl+Alt+S a qualquer momento para ativar/desativar imediatamente a geração de quadros.\n"
            "• Perfis integrados: Default, Film (24 FPS), Video (YouTube) e Oyun (Performans).\n"
            "• O LSFG 3.1 carrega os shaders SPIR-V nativos diretamente do seu Lossless.dll local.",

            "Starte dein Spiel, deinen Browser oder Videoplayer im Fenster- oder randlosen Vollbildmodus.\n\n"
            "• Klicke auf den blauen Button „Skalieren“, um einen 5-Sekunden-Countdown zu starten, und wechsle zum Zielfenster.\n"
            "• Oder drücke jederzeit Strg+Alt+S, um Frame-Generierung + Skalierung sofort ohne Countdown umzuschalten.\n"
            "• Integrierte Profile: Default, Film (24 FPS), Video (YouTube) und Oyun (Performans).\n"
            "• LSFG 3.1 lädt die nativen SPIR-V-Compute-Shader direkt aus deiner lokalen Lossless.dll.",

            "请以窗口模式或无边框全屏模式运行游戏、浏览器或视频播放器。\n\n"
            "• 点击蓝色“缩放”按钮开始 5 秒倒计时，然后切换到目标窗口，无需手动选择窗口。\n"
            "• 或随时按下 Ctrl+Alt+S 立即开关帧生成与缩放，无需倒计时。\n"
            "• 内置预设配置文件：Default、Film (24 FPS)、Video (YouTube) 和 Oyun (Performans)。\n"
            "• 帧生成（LSFG 3.1）直接从本地 Lossless.dll 加载原生 SPIR-V 计算着色器。",

            "ゲーム、ブラウザ、または動画プレーヤーをウィンドウまたはボーダーレス全画面モードで実行してください。\n\n"
            "• 青い「スケール」ボタンをクリックすると5秒カウントダウンが始まり、切り替えたウィンドウを自動認識します。\n"
            "• またはいつでも Ctrl+Alt+S を押すことで、カウントダウンなしで即座にフレーム生成を切り替えられます。\n"
            "• 内蔵プリセット：Default、Film (24 FPS)、Video (YouTube)、Oyun (Performans)。\n"
            "• フレーム生成（LSFG 3.1）はローカルの Lossless.dll からネイティブ SPIR-V シェーダーを直接読み込みます。",

            "अपना गेम, ब्राउज़र या वीडियो प्लेयर विंडोड या बॉर्डरलेस फ़ुलस्क्रीन मोड में चलाएं।\n\n"
            "• 5-सेकंड काउंटडाउन शुरू करने के लिए नीले \"स्केल करें\" बटन पर क्लिक करें और अपनी लक्ष्य विंडो पर स्विच करें।\n"
            "• या बिना किसी काउंटडाउन के तुरंत फ़्रेम जनरेशन चालू/बंद करने के लिए कभी भी Ctrl+Alt+S दबाएं।\n"
            "• इनबिल्ट प्रोफ़ाइल: Default, Film (24 FPS), Video (YouTube), और Oyun (Performans)।\n"
            "• फ़्रेम जनरेशन (LSFG 3.1) सीधे आपकी लोकल Lossless.dll से नेटिव SPIR-V शेडर लोड करता है।"
        }},
    };
    return m;
}
} // namespace

void I18n::setLanguage(const QString& setting) {
    const QString s = setting.trimmed().toLower();
    if (s == "tr" || s == "turkish") { g_lang = Lang::Tr; return; }
    if (s == "en" || s == "english") { g_lang = Lang::En; return; }
    if (s == "fr" || s == "french" || s == "français") { g_lang = Lang::Fr; return; }
    if (s == "es" || s == "spanish" || s == "español") { g_lang = Lang::Es; return; }
    if (s == "pt" || s == "portuguese" || s == "português") { g_lang = Lang::Pt; return; }
    if (s == "de" || s == "german" || s == "deutsch") { g_lang = Lang::De; return; }
    if (s == "zh" || s == "chinese" || s == "中文") { g_lang = Lang::Zh; return; }
    if (s == "ja" || s == "japanese" || s == "日本語") { g_lang = Lang::Ja; return; }
    if (s == "hi" || s == "hindi" || s == "हिन्दी") { g_lang = Lang::Hi; return; }

    const QString sys = QLocale::system().name().toLower();
    if (sys.startsWith("tr")) g_lang = Lang::Tr;
    else if (sys.startsWith("fr")) g_lang = Lang::Fr;
    else if (sys.startsWith("es")) g_lang = Lang::Es;
    else if (sys.startsWith("pt")) g_lang = Lang::Pt;
    else if (sys.startsWith("de")) g_lang = Lang::De;
    else if (sys.startsWith("zh")) g_lang = Lang::Zh;
    else if (sys.startsWith("ja")) g_lang = Lang::Ja;
    else if (sys.startsWith("hi")) g_lang = Lang::Hi;
    else g_lang = Lang::En;
}

Lang I18n::currentLang() {
    return g_lang;
}

QString I18n::tr(const char* key) {
    const auto& m = dict();
    auto it = m.find(key);
    if (it == m.end()) return QString::fromUtf8(key);
    const size_t idx = static_cast<size_t>(g_lang);
    const char* val = (idx < it->second.size() && it->second[idx]) ? it->second[idx] : it->second[0];
    return QString::fromUtf8(val);
}

} // namespace ls
