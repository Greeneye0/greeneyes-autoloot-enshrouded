// Languages in Enshrouded's order: English, German, French, Italian, Spanish, Portuguese (Brazil),
// Polish, Russian, Ukrainian, Turkish, Japanese, Korean, Simplified Chinese, Traditional Chinese,
// Thai.
#include <windows.h>
#include <cstring>
#include "lang.h"
#include "log.h"

namespace lang {
namespace {

constexpr int kLangs = 15;
using Row = const char* [kLangs];

const Row kTable[static_cast<int>(Str::Count)] = {
    // Title
    // (the mod's name, the same in every language)
    {"GREENEYE'S AUTOLOOT", "GREENEYE'S AUTOLOOT", "GREENEYE'S AUTOLOOT", "GREENEYE'S AUTOLOOT", "GREENEYE'S AUTOLOOT", "GREENEYE'S AUTOLOOT", "GREENEYE'S AUTOLOOT", "GREENEYE'S AUTOLOOT", "GREENEYE'S AUTOLOOT", "GREENEYE'S AUTOLOOT", "GREENEYE'S AUTOLOOT", "GREENEYE'S AUTOLOOT", "GREENEYE'S AUTOLOOT", "GREENEYE'S AUTOLOOT", "GREENEYE'S AUTOLOOT"},
    // RowRadius
    {"Radius", "Radius", "Rayon", "Raggio", "Radio",
     "Raio", "Zasięg", "Радиус", "Радіус", "Yarıçap", "範囲",
     "범위", "范围", "範圍", "รัศมี"},
    // RowMine
    {"Auto Loot", "Auto-Loot", "Butin automatique", "Bottino automatico", "Botín automático", "Saque automático", "Auto-zbieranie", "Автосбор", "Автозбирання", "Otomatik toplama", "自動回収", "자동 획득", "自动拾取", "自動拾取", "เก็บอัตโนมัติ"},
    // RowItems
    {"Loose Loot", "Lose Beute", "Butin au sol", "Bottino a terra",
     "Botín suelto", "Itens no chão", "Łupy na ziemi", "Предметы на земле",
     "Предмети на землі", "Yerdeki eşyalar", "落ちているアイテム", "떨어진 아이템", "掉落物",
     "掉落物", "ของที่ตกพื้น"},
    // RowCorpses
    {"Corpses", "Leichen", "Cadavres", "Cadaveri", "Cadáveres",
     "Cadáveres", "Zwłoki", "Трупы", "Трупи", "Cesetler", "死体",
     "시체", "尸体", "屍體", "ซากศพ"},
    // RowHarvest
    {"Harvestables", "Erntbares", "Récoltes", "Raccolti",
     "Cosechables", "Colheitas", "Zbiory", "Растения", "Рослини",
     "Hasat", "収穫物", "수확물", "可采集物", "可採集物", "พืชที่เก็บได้"},
    // RowBosses
    {"Bosses and Elites", "Bosse und Elite", "Boss et élites", "Boss ed élite",
     "Jefes y élites", "Chefes e elites", "Bossowie i elity",
     "Боссы и элита", "Боси та еліта", "Patronlar ve elitler", "ボスと精鋭",
     "보스와 정예", "首领与精英", "首領與精英", "บอสและอีลิท"},
    // RowBases
    {"Inside Bases", "In Basen", "Dans les bases", "Nelle basi",
     "Dentro de bases", "Dentro das bases", "W bazach", "На базах",
     "На базах", "Üslerin içinde", "拠点内", "기지 안", "基地内", "基地內",
     "ภายในฐาน"},
    // RowChests
    {"World Chests",
     "Truhen in der Welt",
     "Coffres du monde",
     "Forzieri nel mondo",
     "Cofres del mundo",
     "Baús do mundo",
     "Skrzynie w świecie",
     "Сундуки в мире",
     "Скрині у світі",
     "Dünyadaki sandıklar",
     "ワールドの宝箱",
     "월드의 상자",
     "世界宝箱",
     "世界寶箱",
     "หีบในโลก"},
    // RowBreak
    {"Smash Objects",
     "Objekte zerschlagen",
     "Briser les objets",
     "Rompi oggetti",
     "Romper objetos",
     "Quebrar objetos",
     "Rozbijanie obiektów",
     "Разбивать предметы",
     "Розбивати предмети",
     "Nesneleri kır",
     "樽や木箱を壊す",
     "물건 부수기",
     "砸碎杂物",
     "砸碎雜物",
     "ทุบสิ่งของ"},
    // RowSalvage
    {"Salvage Gear", "Ausrüstung zerlegen", "Démantèlement", "Riciclo oggetti", "Reciclar equipo", "Reciclar equipamento", "Rozmontuj ekwipunek", "Разбор вещей", "Розбір речей", "Ekipmanı parçala", "装備を回収", "장비 분해", "拆解装备", "拆解裝備", "ย่อยอุปกรณ์"},
    // RowRarity
    {"Highest Rarity",
     "Höchste Seltenheit",
     "Rareté maximale",
     "Rarità massima",
     "Rareza máxima",
     "Raridade máxima",
     "Maks. rzadkość",
     "Макс. редкость",
     "Макс. рідкість",
     "En yüksek nadirlik",
     "レア度の上限",
     "최고 희귀도",
     "最高稀有度",
     "最高稀有度",
     "ความหายากสูงสุด"},
    // RowLevel
    {"Highest Level", "Höchste Stufe", "Niveau maximal", "Livello massimo", "Nivel máximo", "Nível máximo", "Maks. poziom", "Макс. уровень", "Макс. рівень", "En yüksek seviye", "レベルの上限", "최고 아이템 레벨", "最高物品等级", "最高物品等級", "เลเวลไอเทมสูงสุด"},
    // AnyLevel
    {"Any",
     "Alle",
     "Tous",
     "Tutti",
     "Todos",
     "Todos",
     "Każdy",
     "Любой",
     "Будь-який",
     "Hepsi",
     "すべて",
     "전체",
     "不限",
     "不限",
     "ทั้งหมด"},
    // On
    {"On", "An", "Activé", "Sì", "Sí", "Ligado", "Wł.", "Вкл.", "Увімк.", "Açık", "オン", "켜기", "开", "開", "เปิด"},
    // Off
    {"Off", "Aus", "Désactivé", "No", "No", "Desligado", "Wył.", "Выкл.", "Вимк.", "Kapalı", "オフ", "끄기", "关", "關",
     "ปิด"},
    // ItemsButton
    {"Items and Limits", "Gegenstände und Limits", "Objets et limites", "Oggetti e limiti", "Objetos y límites",
     "Itens e limites", "Przedmioty i limity", "Предметы и лимиты", "Предмети та ліміти", "Eşyalar ve sınırlar",
     "アイテムと上限", "아이템 및 한도", "物品与上限", "物品與上限", "ไอเท็มและขีดจำกัด"},
    // Asking
    {"Asking the server...", "Server wird gefragt...", "Demande au serveur...", "Richiesta al server...",
     "Preguntando al servidor...", "Perguntando ao servidor...", "Pytanie serwera...", "Запрос к серверу...",
     "Запит до сервера...", "Sunucuya soruluyor...", "サーバーに問い合わせ中...", "서버에 확인 중...", "正在询问服务器...", "正在詢問伺服器...",
     "กำลังถามเซิร์ฟเวอร์..."},
    // NoAnswer
    {"No answer from the server.", "Keine Antwort vom Server.", "Aucune réponse du serveur.",
     "Nessuna risposta dal server.", "El servidor no responde.", "O servidor não respondeu.",
     "Brak odpowiedzi serwera.", "Сервер не отвечает.", "Сервер не відповідає.", "Sunucudan yanıt yok.",
     "サーバーから応答がありません。", "서버가 응답하지 않습니다.", "服务器没有回应。", "伺服器沒有回應。", "เซิร์ฟเวอร์ไม่ตอบสนอง"},
    // ServerOff
    {"Auto Loot is off on this server.", "Auto-Loot ist auf diesem Server aus.",
     "Le butin automatique est désactivé sur ce serveur.", "Il bottino automatico è disattivato su questo server.",
     "El botín automático está desactivado en este servidor.", "O saque automático está desligado neste servidor.",
     "Automatyczne zbieranie jest wyłączone na tym serwerze.", "Автосбор выключен на этом сервере.",
     "Автозбирання вимкнено на цьому сервері.", "Otomatik toplama bu sunucuda kapalı.", "このサーバーでは自動回収がオフです。",
     "이 서버에서는 자동 획득이 꺼져 있습니다.", "此服务器已关闭自动拾取。", "此伺服器已關閉自動拾取。", "เซิร์ฟเวอร์นี้ปิดการเก็บอัตโนมัติไว้"},
    // OldSettings
    {"This server has an older version of Greeneye's Autoloot. Your own settings work there once it is updated.",
     "Auf diesem Server läuft eine ältere Version von Greeneye's Autoloot. Eigene Einstellungen gelten dort erst nach einem Update.",
     "Ce serveur a une ancienne version de Greeneye's Autoloot. Vos propres réglages y fonctionneront après sa mise à jour.",
     "Questo server ha una versione meno recente di Greeneye's Autoloot. Le tue impostazioni varranno dopo l'aggiornamento.",
     "Este servidor tiene una versión antigua de Greeneye's Autoloot. Tus propios ajustes funcionarán cuando se actualice.",
     "Este servidor tem uma versão antiga do Greeneye's Autoloot. As suas opções vão funcionar depois que ela for atualizada.",
     "Ten serwer ma starszą wersję Greeneye's Autoloot. Twoje ustawienia zadziałają po jego aktualizacji.",
     "На этом сервере старая версия Greeneye's Autoloot. Ваши настройки заработают после её обновления.",
     "На цьому сервері стара версія Greeneye's Autoloot. Ваші налаштування запрацюють після її оновлення.",
     "Bu sunucuda eski bir Greeneye's Autoloot sürümü var. Kendi ayarların, güncellendiğinde çalışır.",
     "このサーバーの Greeneye's Autoloot は古いバージョンです。更新されると自分の設定が使えます。",
     "이 서버의 Greeneye's Autoloot은 이전 버전입니다. 업데이트되면 내 설정을 쓸 수 있습니다.",
     "此服务器的 Greeneye's Autoloot 版本较旧。更新后即可使用你自己的设置。",
     "此伺服器的 Greeneye's Autoloot 版本較舊。更新後即可使用你自己的設定。",
     "เซิร์ฟเวอร์นี้ใช้ Greeneye's Autoloot รุ่นเก่า\u200bการตั้งค่าของคุณ\u200bจะใช้ได้เมื่ออัปเดตแล้ว"},
    // OldServer
    {"Item lists need Greeneye's Autoloot 1.2.0 on the server.", "Gegenstandslisten brauchen Greeneye's Autoloot 1.2.0 auf dem Server.",
     "Les listes d'objets demandent Greeneye's Autoloot 1.2.0 sur le serveur.",
     "Le liste di oggetti richiedono Greeneye's Autoloot 1.2.0 sul server.",
     "Las listas de objetos necesitan Greeneye's Autoloot 1.2.0 en el servidor.",
     "As listas de itens precisam do Greeneye's Autoloot 1.2.0 no servidor.",
     "Listy przedmiotów wymagają Greeneye's Autoloot 1.2.0 na serwerze.",
     "Для списков предметов на сервере нужен Greeneye's Autoloot 1.2.0.",
     "Для списків предметів на сервері потрібен Greeneye's Autoloot 1.2.0.",
     "Eşya listeleri için sunucuda Greeneye's Autoloot 1.2.0 gerekir.", "アイテムリストにはサーバー側に Greeneye's Autoloot 1.2.0 が必要です。",
     "아이템 목록을 쓰려면 서버에 Greeneye's Autoloot 1.2.0이 필요합니다.", "物品列表需要服务器安装 Greeneye's Autoloot 1.2.0。", "物品清單需要伺服器安裝 Greeneye's Autoloot 1.2.0。",
     "รายการไอเท็มต้องใช้ Greeneye's Autoloot 1.2.0 บนเซิร์ฟเวอร์"},
    // Close
    {"Close",
     "Schließen",
     "Fermer",
     "Chiudi",
     "Cerrar",
     "Fechar",
     "Zamknij",
     "Закрыть",
     "Закрити",
     "Kapat",
     "閉じる",
     "닫기",
     "关闭",
     "關閉",
     "ปิด"},
    // Current
    {"Current",
     "Aktuell",
     "Actuel",
     "Attuale",
     "Actual",
     "Atual",
     "Obecnie",
     "Сейчас",
     "Зараз",
     "Şu an",
     "現在",
     "현재",
     "当前",
     "目前",
     "ปัจจุบัน"},
    // Default
    {"Default",
     "Standard",
     "Par défaut",
     "Predefinito",
     "Predeterminado",
     "Padrão",
     "Domyślnie",
     "По умолчанию",
     "Типово",
     "Varsayılan",
     "初期値",
     "기본값",
     "默认",
     "預設",
     "ค่าเริ่มต้น"},
    // QuickTip
    {"On or off while you play",
     "An oder aus, während du spielst",
     "Activer ou désactiver en jeu",
     "Attiva o disattiva mentre giochi",
     "Activar o desactivar mientras juegas",
     "Ligar ou desligar durante o jogo",
     "Włącz lub wyłącz podczas gry",
     "Вкл. или выкл. во время игры",
     "Увімк. або вимк. під час гри",
     "Oynarken aç veya kapat",
     "プレイ中にオン／オフ",
     "플레이 중 켜기/끄기",
     "游戏中开关",
     "遊戲中開關",
     "เปิดหรือปิดระหว่างเล่น"},
    // HelpMine
    {"Picks up what lies around you, so you don't have to. The settings below say what it takes, and from how far away.",
     "Hebt auf, was um dich herum liegt, damit du es nicht musst. Die Einstellungen darunter legen fest, was und aus welcher Entfernung.",
     "Ramasse pour vous ce qui se trouve autour de vous. Les réglages ci-dessous disent quoi prendre, et jusqu'où.",
     "Raccoglie per te ciò che hai intorno. Le impostazioni qui sotto dicono cosa prendere e da quanto lontano.",
     "Recoge por ti lo que hay a tu alrededor. Los ajustes de abajo dicen qué recoge y desde qué distancia.",
     "Pega para você o que está ao seu redor. As opções abaixo dizem o que pegar e de que distância.",
     "Zbiera za ciebie to, co leży wokół. Ustawienia poniżej określają, co zbiera i z jakiej odległości.",
     "Подбирает за вас всё, что лежит вокруг. Настройки ниже решают, что брать и с какого расстояния.",
     "Підбирає за вас усе, що лежить навколо. Налаштування нижче визначають, що брати і з якої відстані.",
     "Çevrendekileri senin yerine toplar. Aşağıdaki ayarlar neyi, ne kadar uzaktan alacağını belirler.",
     "周りにあるものを自動で拾います。何をどの距離から拾うかは、下の設定で決められます。",
     "주변에 있는 것을 대신 주워 줍니다. 무엇을 얼마나 멀리서 주울지는 아래 설정에서 정합니다.",
     "自动拾取你周围的东西。下面的设置决定拾取什么、从多远拾取。",
     "自動拾取你周圍的東西。下面的設定決定拾取什麼、從多遠拾取。",
     "เก็บของรอบตัวให้คุณเอง การตั้งค่าด้านล่างกำหนดว่าจะเก็บอะไร และจากระยะไกลแค่ไหน"},
    // HelpRadius
    {"How far Auto Loot reaches. The ring on the ground shows it while you move the slider.",
     "Wie weit Auto-Loot reicht. Der Ring am Boden zeigt es, während du den Regler bewegst.",
     "Jusqu'où va le butin automatique. L'anneau au sol le montre pendant que vous bougez le curseur.",
     "Fin dove arriva il bottino automatico. L'anello a terra lo mostra mentre sposti il cursore.",
     "Hasta dónde llega el botín automático. El anillo del suelo lo muestra mientras mueves el control.",
     "Até onde vai o saque automático. O anel no chão mostra isso enquanto você move o controle.",
     "Jak daleko sięga automatyczne zbieranie. Krąg na ziemi pokazuje to, gdy przesuwasz suwak.",
     "Как далеко достаёт автосбор. Кольцо на земле показывает это, пока вы двигаете ползунок.",
     "Як далеко сягає автозбирання. Кільце на землі показує це, поки ви рухаєте повзунок.",
     "Otomatik toplamanın ne kadar uzağa ulaştığı. Kaydırıcıyı oynatırken yerdeki halka bunu gösterir.",
     "自動回収が届く距離です。スライダーを動かしている間、地面の輪が範囲を示します。",
     "자동 획득이 닿는 거리입니다. 슬라이더를 움직이는 동안 바닥의 고리가 범위를 보여 줍니다.",
     "自动拾取的距离。移动滑块时，地面上的圆环会显示范围。",
     "自動拾取的距離。移動滑桿時，地面上的圓環會顯示範圍。",
     "ระยะที่เก็บอัตโนมัติเอื้อมถึง วงแหวนบนพื้น\u200bจะแสดงระยะ\u200bขณะที่คุณเลื่อนแถบ"},
    // HelpLoose
    {"Items lying on the ground, such as what defeated enemies drop.",
     "Gegenstände, die am Boden liegen, etwa was besiegte Gegner fallen lassen.",
     "Les objets au sol, comme ceux que laissent tomber les ennemis vaincus.",
     "Gli oggetti a terra, come quelli lasciati dai nemici sconfitti.",
     "Objetos en el suelo, como los que sueltan los enemigos derrotados.",
     "Itens no chão, como os que inimigos derrotados deixam cair.",
     "Przedmioty leżące na ziemi, na przykład to, co upuszczają pokonani wrogowie.",
     "Предметы на земле, например то, что роняют побеждённые враги.",
     "Предмети на землі, наприклад те, що впускають переможені вороги.",
     "Yerde duran eşyalar, örneğin yenilen düşmanların düşürdükleri.",
     "倒した敵が落としたものなど、地面に落ちているアイテムです。",
     "쓰러뜨린 적이 떨어뜨린 것처럼 바닥에 놓인 아이템입니다.",
     "掉在地上的物品，例如被击败的敌人掉落的东西。",
     "掉在地上的物品，例如被擊敗的敵人掉落的東西。",
     "ไอเท็มที่ตกอยู่บนพื้น เช่น ของที่ศัตรูที่ถูกปราบทำตก"},
    // HelpCorpses
    {"Searches defeated enemies for you, just as pressing E does, and takes special items too.",
     "Durchsucht besiegte Gegner für dich, genau wie mit E, und nimmt auch besondere Gegenstände mit.",
     "Fouille les ennemis vaincus à votre place, comme avec E, et prend aussi les objets spéciaux.",
     "Perquisisce per te i nemici sconfitti, come premendo E, e prende anche gli oggetti speciali.",
     "Registra por ti a los enemigos derrotados, igual que con E, y recoge también los objetos especiales.",
     "Vasculha os inimigos derrotados por você, como ao apertar E, e pega também os itens especiais.",
     "Przeszukuje za ciebie pokonanych wrogów, tak jak klawisz E, i zabiera też przedmioty specjalne.",
     "Обыскивает за вас побеждённых врагов, как при нажатии E, и забирает и особые предметы.",
     "Обшукує за вас переможених ворогів, як і клавіша E, і забирає й особливі предмети.",
     "Yenilen düşmanları, E'ye basmışsın gibi, senin yerine arar ve özel eşyaları da alır.",
     "E を押したときと同じように倒した敵を調べ、特別なアイテムも回収します。",
     "E를 누른 것처럼 쓰러뜨린 적을 대신 뒤져 특별한 아이템까지 가져옵니다.",
     "像按 E 一样替你搜索被击败的敌人，特殊物品也会一并拿走。",
     "像按 E 一樣替你搜索被擊敗的敵人，特殊物品也會一併拿走。",
     "ค้นศัตรูที่ถูกปราบให้คุณเหมือนกด E และเก็บไอเท็มพิเศษด้วย"},
    // HelpHarvest
    {"Wild plants, and your crops once they are fully grown. Young ones stay in the ground, and so does everything that needs a tool. Wasp nests are broken open for their honey and wax.",
     "Wilde Pflanzen und deine Feldfrüchte, sobald sie ausgewachsen sind. Junge bleiben stehen, ebenso alles, wofür man ein Werkzeug braucht. Wespennester werden für Honig und Wachs aufgebrochen.",
     "Les plantes sauvages, et vos cultures une fois mûres. Les jeunes restent en terre, comme tout ce qui demande un outil. Les nids de guêpes sont ouverts pour leur miel et leur cire.",
     "Piante selvatiche e le tue colture una volta mature. Quelle giovani restano nel terreno, come tutto ciò che richiede un attrezzo. I nidi di vespe vengono aperti per miele e cera.",
     "Plantas silvestres y tus cultivos cuando están maduros. Los jóvenes se quedan en la tierra, igual que todo lo que necesita una herramienta. Los nidos de avispas se rompen para sacar miel y cera.",
     "Plantas silvestres e suas plantações quando estão maduras. As jovens ficam na terra, assim como tudo que exige ferramenta. Ninhos de vespas são quebrados para tirar mel e cera.",
     "Dzikie rośliny oraz twoje uprawy, gdy w pełni dojrzeją. Młode zostają w ziemi, tak jak wszystko, co wymaga narzędzia. Gniazda os są rozbijane dla miodu i wosku.",
     "Дикие растения и ваши посевы, когда они полностью созреют. Молодые остаются в земле, как и всё, для чего нужен инструмент. Осиные гнёзда разбиваются ради мёда и воска.",
     "Дикі рослини та ваші посіви, коли вони повністю дозріють. Молоді лишаються в землі, як і все, для чого потрібен інструмент. Осині гнізда розбиваються заради меду й воску.",
     "Yabani bitkiler ve tamamen büyüdüğünde ekinlerin. Körpe olanlar toprakta kalır, alet gerektiren her şey de öyle. Yaban arısı yuvaları bal ve bal mumu için kırılır.",
     "野生の植物と、育ちきった作物です。育ちかけのものや、道具が必要なものはそのまま残します。ハチの巣は壊して、ハチミツとワックスを取ります。",
     "야생 식물과 다 자란 작물입니다. 덜 자란 것과 도구가 필요한 것은 그대로 둡니다. 말벌집은 부수어 꿀과 밀랍을 얻습니다.",
     "野生植物，以及完全成熟的作物。未成熟的和需要工具的都会留在原地。黄蜂巢会被打破，以取得蜂蜜和蜡。",
     "野生植物，以及完全成熟的作物。未成熟的和需要工具的都會留在原地。黃蜂巢會被打破，以取得蜂蜜和蜂蠟。",
     "พืชป่า และพืชผลของคุณเมื่อโตเต็มที่แล้ว ต้นอ่อนและสิ่งที่ต้องใช้เครื่องมือ\u200bจะถูกปล่อยไว้ รังต่อจะถูกทุบ\u200bเพื่อเอาน้ำผึ้ง\u200bและขี้ผึ้ง"},
    // HelpBosses
    {"Takes the loot of bosses and elites too. Turn it off to open theirs yourself.",
     "Nimmt auch die Beute von Bossen und Elitegegnern. Schalte es aus, um sie selbst zu öffnen.",
     "Prend aussi le butin des boss et des élites. Désactivez-le pour l'ouvrir vous-même.",
     "Prende anche il bottino di boss ed élite. Disattivalo per aprirlo da te.",
     "Recoge también el botín de jefes y élites. Desactívalo para abrirlo tú.",
     "Pega também o saque de chefes e elites. Desligue para abri-lo por conta própria.",
     "Zabiera też łupy bossów i elit. Wyłącz, aby otwierać je samodzielnie.",
     "Забирает и добычу боссов и элиты. Выключите, чтобы открывать её самостоятельно.",
     "Забирає й здобич босів та еліти. Вимкніть, щоб відкривати її самостійно.",
     "Patronların ve elitlerin ganimetini de alır. Kendin açmak için kapat.",
     "ボスと精鋭の戦利品も回収します。自分で開けたいときはオフにします。",
     "보스와 정예의 전리품도 가져옵니다. 직접 열고 싶으면 끄세요.",
     "也会拿走首领与精英的战利品。想自己打开就关掉它。",
     "也會拿走首領與精英的戰利品。想自己打開就關掉它。",
     "เก็บของจากบอสและอีลิทด้วย ปิดไว้หากอยากเปิดเอง"},
    // HelpBases
    {"Works inside bases too. Turn it off to leave everything there alone, such as your farm.",
     "Arbeitet auch in Basen. Schalte es aus, um dort alles in Ruhe zu lassen, etwa deine Felder.",
     "Fonctionne aussi dans les bases. Désactivez-le pour tout y laisser en place, comme votre ferme.",
     "Funziona anche nelle basi. Disattivalo per lasciare tutto lì com'è, per esempio i tuoi campi.",
     "Funciona también dentro de las bases. Desactívalo para no tocar nada allí, como tu granja.",
     "Funciona também dentro das bases. Desligue para não mexer em nada lá, como na sua fazenda.",
     "Działa też w bazach. Wyłącz, aby niczego tam nie ruszać, na przykład twojej farmy.",
     "Работает и на базах. Выключите, чтобы там ничего не трогать, например вашу ферму.",
     "Працює і на базах. Вимкніть, щоб там нічого не чіпати, наприклад вашу ферму.",
     "Üslerin içinde de çalışır. Oradaki hiçbir şeye, örneğin çiftliğine, dokunmaması için kapat.",
     "拠点の中でも回収します。オフにすると、畑など拠点内のものには触れません。",
     "기지 안에서도 작동합니다. 끄면 농장처럼 기지 안에 있는 것은 건드리지 않습니다.",
     "在基地内也会拾取。关掉后，基地里的一切（例如你的农场）都不会被动。",
     "在基地內也會拾取。關掉後，基地裡的一切（例如你的農場）都不會被動。",
     "ทำงานในฐานด้วย ปิดไว้หากไม่อยากให้แตะต้องสิ่งใดในนั้น เช่น ฟาร์มของคุณ"},
    // HelpChests
    {"Opens chests within your radius and takes what your item list and limits allow. The rest stays inside. Trapped chests are opened too, which sets off the trap. One that needs a lockpick is opened if you carry one, which uses it up. Other locked chests and your own storage stay shut.",
     "Öffnet Truhen in deinem Radius und nimmt heraus, was deine Liste und deine Limits zulassen. Der Rest bleibt darin. Auch Truhen mit Fallen werden geöffnet, was die Falle auslöst. Braucht eine einen Dietrich, wird deiner dafür verbraucht. Andere verschlossene Truhen und deine eigenen Lager bleiben zu.",
     "Ouvre les coffres dans votre rayon et prend ce que votre liste et vos limites permettent. Le reste y demeure. Les coffres piégés sont ouverts aussi, ce qui déclenche le piège. Si un crochet est nécessaire, l'un des vôtres est utilisé. Les autres coffres verrouillés et vos propres coffres restent fermés.",
     "Apre i forzieri nel tuo raggio e prende ciò che lista e limiti consentono. Il resto rimane dentro. Apre anche quelli con trappole, facendole scattare. Se serve un grimaldello, ne consuma uno dei tuoi. Gli altri chiusi a chiave e i tuoi contenitori restano chiusi.",
     "Abre los cofres dentro de tu radio y toma lo que permiten tu lista y tus límites. El resto se queda dentro. También abre los que tienen trampas, y eso las activa. Si hace falta una ganzúa, gasta una de las tuyas. Los demás cofres cerrados y los tuyos no se abren.",
     "Abre os baús dentro do seu raio e pega o que sua lista e seus limites permitem. O resto fica dentro. Baús com armadilha também são abertos, o que aciona a armadilha. Se for preciso uma gazua, uma das suas é gasta. Outros baús trancados e os seus próprios ficam fechados.",
     "Otwiera skrzynie w twoim zasięgu i zabiera to, na co pozwalają lista i limity. Reszta zostaje w środku. Otwiera też skrzynie z pułapkami, co uruchamia pułapkę. Jeśli potrzebny jest wytrych, zużywa jeden z twoich. Inne zamknięte oraz twoje własne skrzynie pozostają zamknięte.",
     "Открывает сундуки в вашем радиусе и берёт то, что разрешают список и лимиты. Остальное остаётся внутри. Сундуки с ловушками тоже открываются, и ловушка срабатывает. Если нужна отмычка, тратится одна из ваших. Другие запертые и ваши собственные сундуки не открываются.",
     "Відкриває скрині у вашому радіусі і бере те, що дозволяють список і ліміти. Решта лишається всередині. Скрині з пастками теж відкриваються, і пастка спрацьовує. Якщо потрібна відмичка, витрачається одна з ваших. Інші замкнені та ваші власні скрині не відкриваються.",
     "Yarıçapındaki sandıkları açar, listenin ve limitlerinin izin verdiklerini alır. Gerisi içinde kalır. Tuzaklı sandıklar da açılır ve bu, tuzağı tetikler. Maymuncuk gerekiyorsa seninkilerden biri harcanır. Diğer kilitli sandıklar ve kendi sandıkların açılmaz.",
     "範囲内の宝箱を開け、リストと上限に合うものだけを取ります。残りは中に置いておきます。罠のある宝箱も開け、その罠が作動します。ピッキング用具が必要な宝箱は、持っていれば1つ使って開けます。それ以外の鍵のかかった宝箱と自分の収納箱は開けません。",
     "범위 안의 상자를 열고 목록과 한도에 맞는 것만 가져옵니다. 나머지는 그대로 둡니다. 함정이 있는 상자도 열며, 이때 함정이 작동합니다. 자물쇠따개가 필요한 상자는 갖고 있으면 하나를 써서 엽니다. 그 밖의 잠긴 상자와 내 보관함은 열지 않습니다.",
     "打开你范围内的宝箱，只取清单和上限允许的物品，其余留在箱内。带陷阱的宝箱也会打开，并会触发陷阱。需要开锁器的宝箱，若你带着就会消耗一个来打开。其他上锁的宝箱和你自己的储物箱不会打开。",
     "打開你範圍內的寶箱，只取清單和上限允許的物品，其餘留在箱內。帶陷阱的寶箱也會打開，並會觸發陷阱。需要撬鎖工具的寶箱，若你帶著就會消耗一個來打開。其他上鎖的寶箱和你自己的儲物箱不會打開。",
     "เปิดหีบที่อยู่ในรัศมีของคุณ\u200bและหยิบของตามรายการ\u200bและขีดจำกัดของคุณ ที่เหลือจะอยู่ในหีบ หีบที่มีกับดัก\u200bก็จะถูกเปิดด้วย\u200bและกับดักจะทำงาน หีบที่ต้องใช้\u200bที่สะเดาะกุญแจ\u200bจะถูกเปิดโดยใช้ของคุณหนึ่งชิ้น \u200bหีบล็อกอื่น ๆ \u200bและหีบเก็บของของคุณ\u200bจะไม่ถูกเปิด"},
    // HelpBreak
    {"Smashes barrels, crates, jars and furniture within your radius and picks up what falls out, if your item list and limits allow it. Nothing in or near a base is touched, not even an abandoned one. Whatever a chest or something else you can use stands on stays whole.",
     "Zerschlägt Fässer, Kisten, Krüge und Möbel in deinem Radius und hebt auf, was herausfällt, wenn Liste und Limits es zulassen. In und nahe bei Basen bleibt alles heil, auch bei aufgegebenen. Ebenso alles, worauf eine Truhe oder etwas anderes Benutzbares steht.",
     "Brise les tonneaux, caisses, jarres et meubles dans votre rayon et ramasse ce qui en tombe, si votre liste et vos limites le permettent. Rien n'est touché dans une base ni à côté, même abandonnée. Ce qui porte un coffre ou un autre objet utilisable reste intact.",
     "Rompe barili, casse, giare e mobili nel tuo raggio e raccoglie ciò che ne cade, se lista e limiti lo consentono. Non tocca nulla dentro o vicino a una base, nemmeno se abbandonata. Resta intatto anche ciò che regge un forziere o un altro oggetto utilizzabile.",
     "Rompe barriles, cajas, tinajas y muebles dentro de tu radio y recoge lo que cae, si tu lista y tus límites lo permiten. No toca nada dentro ni cerca de una base, aunque esté abandonada. Tampoco lo que sostiene un cofre u otro objeto utilizable.",
     "Quebra barris, caixotes, jarros e móveis dentro do seu raio e pega o que cai, se sua lista e seus limites permitirem. Nada é tocado dentro ou perto de uma base, mesmo abandonada. O que sustenta um baú ou outro objeto utilizável também fica inteiro.",
     "Rozbija beczki, skrzynki, dzbany i meble w twoim zasięgu i podnosi to, co z nich wypadnie, jeśli pozwalają na to lista i limity. Niczego nie rusza w bazach ani tuż obok, także opuszczonych. Zostawia też to, na czym stoi skrzynia lub inny obiekt, którego można użyć.",
     "Разбивает бочки, ящики, кувшины и мебель в вашем радиусе и подбирает то, что выпало, если это разрешают список и лимиты. На базах и рядом с ними ничего не трогает, даже на заброшенных. Не трогает и то, на чём стоит сундук или другой предмет, который можно использовать.",
     "Розбиває бочки, ящики, глечики та меблі у вашому радіусі й підбирає те, що випало, якщо це дозволяють список і ліміти. На базах і поруч із ними нічого не чіпає, навіть на покинутих. Не чіпає й те, на чому стоїть скриня чи інший предмет, який можна використати.",
     "Yarıçapındaki fıçıları, kasaları, küpleri ve mobilyaları kırar, listen ve limitlerin izin veriyorsa düşenleri toplar. Üslerin içinde ve yakınında hiçbir şeye dokunmaz, terk edilmiş olsalar bile. Üzerinde sandık ya da kullanılabilir başka bir şey duranları da kırmaz.",
     "範囲内の樽、木箱、壺、家具を壊し、リストと上限に合うものが落ちたら拾います。拠点の中とそのすぐ近くでは、放棄された拠点でも何も壊しません。宝箱や使えるものが載っているものも壊しません。",
     "범위 안의 통, 나무 궤짝, 항아리, 가구를 부수고 목록과 한도에 맞는 것이 떨어지면 줍습니다. 기지 안과 바로 근처에서는 버려진 기지라도 아무것도 부수지 않습니다. 위에 상자나 사용할 수 있는 물건이 놓인 것도 부수지 않습니다.",
     "砸碎你范围内的木桶、板条箱、罐子和家具，并拾取掉出来的、清单和上限允许的物品。基地内和基地旁的东西一律不碰，废弃的基地也一样。上面放着宝箱或其他可使用物品的也不会砸。",
     "砸碎你範圍內的木桶、板條箱、罐子和家具，並拾取掉出來的、清單和上限允許的物品。基地內和基地旁的東西一律不碰，廢棄的基地也一樣。上面放著寶箱或其他可使用物品的也不會砸。",
     "ทุบถัง ลังไม้ ไห และเฟอร์นิเจอร์\u200bในรัศมีของคุณ\u200bแล้วเก็บของที่ตกลงมา\u200bหากรายการ\u200bและขีดจำกัดของคุณอนุญาต จะไม่แตะต้องสิ่งใด\u200bในฐานหรือใกล้ฐาน\u200bแม้เป็นฐานร้าง สิ่งที่มีหีบ\u200bหรือของที่ใช้ได้วางอยู่ข้างบน\u200bก็จะไม่ถูกทุบ"},
    // HelpSalvage
    {"Turns gear it has picked up into runes, if its rarity and its level are not above the two below. Salvaged gear is gone for good.",
     "Macht aufgehobene Ausrüstung zu Runen, wenn Seltenheit und Stufe die beiden Werte darunter nicht übersteigen. Zerlegtes ist endgültig weg.",
     "Transforme en runes l'équipement ramassé, si sa rareté et son niveau ne dépassent pas les deux valeurs ci-dessous. L'équipement démantelé est perdu pour de bon.",
     "Trasforma in rune l'equipaggiamento raccolto, se rarità e livello non superano i due valori qui sotto. Ciò che viene riciclato è perso per sempre.",
     "Convierte en runas el equipo recogido, si su rareza y su nivel no superan los dos valores de abajo. El equipo reciclado se pierde para siempre.",
     "Transforma em runas o equipamento recolhido, se a raridade e o nível não passarem dos dois valores abaixo. O que for reciclado se perde para sempre.",
     "Zamienia zebrany ekwipunek w runy, jeśli rzadkość i poziom nie przekraczają dwóch wartości poniżej. Rozmontowany ekwipunek przepada na zawsze.",
     "Превращает подобранное снаряжение в руны, если его редкость и уровень не выше двух значений ниже. Разобранное не вернуть.",
     "Перетворює підібране спорядження на руни, якщо його рідкість і рівень не вищі за два значення нижче. Розібране не повернути.",
     "Toplanan ekipmanı, nadirliği ve seviyesi aşağıdaki iki değeri aşmıyorsa rünlere çevirir. Parçalanan ekipman geri gelmez.",
     "拾った装備のうち、レア度とレベルが下の2つの値以下のものをルーンに変えます。回収した装備は元に戻せません。",
     "주운 장비의 희귀도와 레벨이 아래 두 값을 넘지 않으면 룬으로 바꿉니다. 분해한 장비는 되돌릴 수 없습니다.",
     "把拾取到的、稀有度和等级都不超过下面两项的装备变成符文。拆解后的装备无法恢复。",
     "把拾取到的、稀有度和等級都不超過下面兩項的裝備變成符文。拆解後的裝備無法恢復。",
     "เปลี่ยนอุปกรณ์ที่เก็บได้เป็นรูน หากความหายากและเลเวล\u200bไม่เกินสองค่าด้านล่าง อุปกรณ์ที่ย่อยแล้วจะหายไปถาวร"},
    // HelpRarity
    {"The rarest gear it may salvage. Anything rarer is kept.",
     "Die seltenste Ausrüstung, die zerlegt werden darf. Alles Seltenere bleibt.",
     "L'équipement le plus rare qu'il peut démanteler. Tout ce qui est plus rare est gardé.",
     "L'equipaggiamento più raro che può riciclare. Tutto ciò che è più raro resta.",
     "El equipo más raro que puede reciclar. Todo lo más raro se conserva.",
     "O equipamento mais raro que pode ser reciclado. Tudo que for mais raro é mantido.",
     "Najrzadszy ekwipunek, który wolno rozmontować. Wszystko rzadsze zostaje.",
     "Самое редкое снаряжение, которое можно разбирать. Всё более редкое остаётся.",
     "Найрідкісніше спорядження, яке можна розбирати. Усе рідкісніше лишається.",
     "Parçalanabilecek en nadir ekipman. Daha nadir olan her şey saklanır.",
     "回収してよい装備の最高レア度です。それより上のものは残します。",
     "분해해도 되는 가장 높은 희귀도입니다. 그보다 희귀한 것은 남겨 둡니다.",
     "允许拆解的最高稀有度。更稀有的都会保留。",
     "允許拆解的最高稀有度。更稀有的都會保留。",
     "ความหายากสูงสุดที่ย่อยได้ สิ่งที่หายากกว่านั้นจะถูกเก็บไว้"},
    // HelpLevel
    {"The highest level of gear it may salvage. Anything above it is kept.",
     "Die höchste Stufe, die zerlegt werden darf. Alles darüber bleibt.",
     "Le niveau d'équipement maximal qu'il peut démanteler. Tout ce qui est au-dessus est gardé.",
     "Il livello massimo dell'equipaggiamento che può riciclare. Tutto ciò che è superiore resta.",
     "El nivel máximo del equipo que puede reciclar. Todo lo que esté por encima se conserva.",
     "O nível máximo do equipamento que pode ser reciclado. Tudo acima disso é mantido.",
     "Najwyższy poziom ekwipunku, który wolno rozmontować. Wszystko powyżej zostaje.",
     "Наивысший уровень снаряжения, которое можно разбирать. Всё выше остаётся.",
     "Найвищий рівень спорядження, яке можна розбирати. Усе вище лишається.",
     "Parçalanabilecek en yüksek ekipman seviyesi. Üzerindeki her şey saklanır.",
     "回収してよい装備の最高レベルです。それを超えるものは残します。",
     "분해해도 되는 장비의 최고 레벨입니다. 그보다 높은 것은 남겨 둡니다.",
     "允许拆解的最高装备等级。高于它的都会保留。",
     "允許拆解的最高裝備等級。高於它的都會保留。",
     "เลเวลอุปกรณ์สูงสุดที่ย่อยได้ สิ่งที่สูงกว่านั้นจะถูกเก็บไว้"},
    // HelpItems
    {"Choose item by item what to pick up, and how many to stop at. Limits count your backpack and the storage in all bases.",
     "Wähle für jeden Gegenstand, ob er mitkommt und bei welcher Menge Schluss ist. Limits zählen deinen Rucksack und die Lager aller Basen.",
     "Choisissez objet par objet ce qu'il faut prendre, et à combien s'arrêter. Les limites comptent votre sac et le stockage de toutes les bases.",
     "Scegli oggetto per oggetto cosa prendere e a quanti fermarsi. I limiti contano lo zaino e i depositi di tutte le basi.",
     "Elige objeto por objeto qué recoger y en cuántos parar. Los límites cuentan tu mochila y el almacén de todas las bases.",
     "Escolha item por item o que pegar e em quantos parar. Os limites contam sua mochila e o estoque de todas as bases.",
     "Wybierz dla każdego przedmiotu, czy go zbierać i przy ilu przestać. Limity liczą plecak i magazyny wszystkich baz.",
     "Выберите для каждого предмета, брать ли его и на каком количестве остановиться. Лимиты учитывают рюкзак и хранилища всех баз.",
     "Виберіть для кожного предмета, чи брати його і на якій кількості зупинитися. Ліміти враховують рюкзак і сховища всіх баз.",
     "Her eşya için alınıp alınmayacağını ve kaçta durulacağını seç. Sınırlar sırt çantanı ve tüm üslerdeki depoları sayar.",
     "アイテムごとに、拾うかどうかと何個で止めるかを選べます。上限はバックパックと全拠点の保管庫の合計です。",
     "아이템마다 주울지, 몇 개에서 멈출지 정합니다. 한도는 배낭과 모든 기지의 보관함을 합쳐 셉니다.",
     "逐个选择要拾取哪些物品，以及到多少个为止。上限计算背包和所有基地的储物。",
     "逐個選擇要拾取哪些物品，以及到多少個為止。上限計算背包和所有基地的儲物。",
     "เลือกทีละไอเท็มว่าจะเก็บอะไร และหยุดที่จำนวนเท่าใด ขีดจำกัดนับรวม\u200bกระเป๋าและที่เก็บของ\u200bในทุกฐาน"},
    // Simple
    {"Simple", "Einfach", "Simple", "Semplice", "Simple", "Simples", "Prosty", "Просто", "Просто", "Basit", "シンプル", "기본", "简单", "簡單", "แบบง่าย"},
    // OwnLimits
    {"Limits for single items",
     "Limits für einzelne Gegenstände",
     "Limites par objet",
     "Limiti per singolo oggetto",
     "Límites por objeto",
     "Limites por item",
     "Limity pojedynczych przedmiotów",
     "Лимиты для отдельных предметов",
     "Ліміти для окремих предметів",
     "Tek eşya limitleri",
     "アイテムごとの上限",
     "아이템별 한도",
     "单个物品的上限",
     "單個物品的上限",
     "ขีดจำกัดของแต่ละไอเทม"},
    // OwnLimitsHelp
    {"Pick an item to give it a limit of its own. All others follow your limit above.",
     "Wähle einen Gegenstand, um ihm ein eigenes Limit zu geben. Für alle anderen gilt dein Limit oben.",
     "Choisissez un objet pour lui donner sa propre limite. Les autres suivent votre limite ci-dessus.",
     "Scegli un oggetto per dargli un limite proprio. Per gli altri vale il tuo limite qui sopra.",
     "Elige un objeto para darle su propio límite. Los demás siguen tu límite de arriba.",
     "Escolha um item para dar a ele um limite próprio. Os demais seguem o seu limite acima.",
     "Wybierz przedmiot, aby nadać mu własny limit. Pozostałe mają twój limit podany wyżej.",
     "Выберите предмет, чтобы задать ему свой лимит. Для остальных действует ваш лимит выше.",
     "Виберіть предмет, щоб задати йому власний ліміт. Для решти діє ваш ліміт вище.",
     "Kendi limitini vermek için bir eşya seç. Diğerleri yukarıdaki limitine uyar.",
     "アイテムを選ぶと、個別の上限を設定できます。ほかは上の上限に従います。",
     "아이템을 고르면 개별 한도를 정할 수 있습니다. 나머지는 위의 한도를 따릅니다.",
     "选择一个物品，为它单独设置上限。其他物品按上方的上限处理。",
     "選擇一個物品，為它單獨設定上限。其他物品依上方的上限處理。",
     "เลือกไอเทมเพื่อกำหนดขีดจำกัดเฉพาะ ไอเทมอื่นใช้ขีดจำกัดของคุณด้านบน"},
    // EnterWorld
    {"Enter a world to see your item list.",
     "Betritt eine Welt, um deine Liste zu sehen.",
     "Entrez dans un monde pour voir votre liste.",
     "Entra in un mondo per vedere la tua lista.",
     "Entra en un mundo para ver tu lista.",
     "Entre em um mundo para ver sua lista.",
     "Wejdź do świata, aby zobaczyć swoją listę.",
     "Войдите в мир, чтобы увидеть свой список.",
     "Увійдіть у світ, щоб побачити свій список.",
     "Listeni görmek için bir dünyaya gir.",
     "ワールドに入ると、リストが表示されます。",
     "월드에 들어가면 목록이 표시됩니다.",
     "进入世界后即可查看你的清单。",
     "進入世界後即可查看你的清單。",
     "เข้าโลกเพื่อดูรายการของคุณ"},
    // WhatToPick
    {"What to pick up", "Was aufgehoben wird", "Que ramasser", "Cosa raccogliere", "Qué recoger", "O que pegar", "Co zbierać", "Что подбирать", "Що підбирати", "Ne toplansın", "拾うもの", "주울 것", "拾取内容", "拾取內容", "สิ่งที่จะเก็บ"},
    // AllExcept
    {"Everything except your list", "Alles außer deiner Liste", "Tout sauf votre liste", "Tutto tranne la tua lista", "Todo menos tu lista", "Tudo menos a sua lista", "Wszystko oprócz twojej listy", "Всё, кроме вашего списка", "Усе, крім вашого списку", "Listendekiler hariç her şey", "リスト以外すべて", "목록을 제외한 모두", "除你的列表外全部", "除你的清單外全部", "ทุกอย่างยกเว้นในรายการของคุณ"},
    // OnlyThese
    {"Only your list", "Nur deine Liste", "Seulement votre liste", "Solo la tua lista", "Solo tu lista", "Só a sua lista", "Tylko twoja lista", "Только ваш список", "Лише ваш список", "Yalnızca listendekiler", "リストのものだけ", "목록에 있는 것만", "仅你的列表", "僅你的清單", "เฉพาะในรายการของคุณ"},
    // ListSkip
    {"Your list: not picked up", "Deine Liste: bleibt liegen", "Votre liste : non ramassés", "La tua lista: non raccolti", "Tu lista: no se recoge", "Sua lista: não pegar", "Twoja lista: niezbierane", "Ваш список: не подбирается", "Ваш список: не підбирається", "Listen: toplanmaz", "リスト：拾わない", "내 목록: 줍지 않음", "你的列表：不拾取", "你的清單：不拾取", "รายการของคุณ: ไม่เก็บ"},
    // ListTake
    {"Your list: picked up", "Deine Liste: wird aufgehoben", "Votre liste : ramassés", "La tua lista: raccolti", "Tu lista: se recoge", "Sua lista: pegar", "Twoja lista: zbierane", "Ваш список: подбирается", "Ваш список: підбирається", "Listen: toplanır", "リスト：拾う", "내 목록: 주움", "你的列表：拾取", "你的清單：拾取", "รายการของคุณ: เก็บ"},
    // AddItem
    {"Add an item", "Gegenstand hinzufügen", "Ajouter un objet", "Aggiungi un oggetto", "Añadir un objeto", "Adicionar um item", "Dodaj przedmiot", "Добавить предмет", "Додати предмет", "Eşya ekle", "アイテムを追加", "아이템 추가", "添加物品", "新增物品", "เพิ่มไอเท็ม"},
    // Add
    {"Add", "Hinzufügen", "Ajouter", "Aggiungi", "Añadir", "Adicionar", "Dodaj", "Добавить", "Додати", "Ekle", "追加", "추가", "添加", "新增", "เพิ่ม"},
    // Remove
    {"Remove", "Entfernen", "Retirer", "Rimuovi", "Quitar", "Remover", "Usuń", "Убрать", "Прибрати", "Kaldır", "外す", "제거", "移除", "移除", "เอาออก"},
    // EmptySkip
    {"Empty: everything is picked up, up to your limits.", "Leer: Alles wird aufgehoben, bis zu deinen Limits.", "Vide : tout est ramassé, jusqu'à vos limites.", "Vuota: si raccoglie tutto, fino ai tuoi limiti.", "Vacía: se recoge todo, hasta tus límites.", "Vazia: tudo é pego, até os seus limites.", "Pusta: zbierane jest wszystko, do twoich limitów.", "Пусто: подбирается всё, в пределах ваших лимитов.", "Порожньо: підбирається все, у межах ваших лімітів.", "Boş: limitlerine kadar her şey toplanır.", "空です。上限まですべて拾います。", "비어 있음: 한도까지 모두 줍습니다.", "为空：在上限内全部拾取。", "為空：在上限內全部拾取。", "ว่างเปล่า: เก็บทุกอย่าง\u200bจนถึงขีดจำกัดของคุณ"},
    // EmptyOnly
    {"Empty: nothing is picked up.", "Leer: Nichts wird aufgehoben.", "Vide : rien n'est ramassé.", "Vuota: non si raccoglie nulla.", "Vacía: no se recoge nada.", "Vazia: nada é pego.", "Pusta: nic nie jest zbierane.", "Пусто: ничего не подбирается.", "Порожньо: нічого не підбирається.", "Boş: hiçbir şey toplanmaz.", "空です。何も拾いません。", "비어 있음: 아무것도 줍지 않습니다.", "为空：不拾取任何物品。", "為空：不拾取任何物品。", "ว่างเปล่า: ไม่เก็บอะไรเลย"},
    // Advanced
    {"Advanced", "Erweitert", "Avancé", "Avanzata", "Avanzada", "Avançado", "Zaawansowany", "Подробно", "Докладно", "Gelişmiş", "詳細", "고급", "高级", "進階", "ขั้นสูง"},
    // ItemsTitle
    {"ITEMS AND LIMITS", "GEGENSTÄNDE UND LIMITS", "OBJETS ET LIMITES", "OGGETTI E LIMITI", "OBJETOS Y LÍMITES",
     "ITENS E LIMITES", "PRZEDMIOTY I LIMITY", "ПРЕДМЕТЫ И ЛИМИТЫ", "ПРЕДМЕТИ ТА ЛІМІТИ", "EŞYALAR VE SINIRLAR",
     "アイテムと上限", "아이템 및 한도", "物品与上限", "物品與上限", "ไอเท็มและขีดจำกัด"},
    // Search
    {"Type to search", "Tippen zum Suchen", "Tapez pour chercher", "Scrivi per cercare", "Escribe para buscar",
     "Digite para buscar", "Pisz, aby szukać", "Введите название", "Введіть назву", "Aramak için yaz", "入力して検索",
     "입력하여 검색", "输入以搜索", "輸入以搜尋", "พิมพ์เพื่อค้นหา"},
    // YourList
    {"Your list", "Deine Liste", "Votre liste", "La tua lista", "Tu lista", "Sua lista", "Twoja lista", "Ваш список", "Ваш список", "Listen", "リスト", "내 목록", "你的列表", "你的清單", "รายการของคุณ"},
    // EmptyOwn
    {"No items of your own here yet.\nType to search every item in the game, or choose a category.", "Hier sind noch keine eigenen Gegenstände.\nTippe, um alle Gegenstände des Spiels zu durchsuchen, oder wähle eine Kategorie.", "Aucun objet à vous ici pour l'instant.\nTapez pour chercher parmi tous les objets du jeu, ou choisissez une catégorie.", "Qui non c'è ancora nessun tuo oggetto.\nScrivi per cercare tra tutti gli oggetti del gioco o scegli una categoria.", "Aquí todavía no hay objetos tuyos.\nEscribe para buscar entre todos los objetos del juego o elige una categoría.", "Ainda não há itens seus aqui.\nDigite para buscar entre todos os itens do jogo ou escolha uma categoria.", "Nie ma tu jeszcze twoich przedmiotów.\nPisz, aby przeszukać wszystkie przedmioty w grze, albo wybierz kategorię.", "Здесь пока нет ваших предметов.\nВведите название для поиска по всей игре или выберите категорию.", "Тут поки немає ваших предметів.\nВведіть назву для пошуку по всій грі або виберіть категорію.", "Burada henüz sana ait bir eşya yok.\nOyundaki tüm eşyalarda aramak için yaz veya bir kategori seç.", "まだ自分で選んだアイテムはありません。\n入力してゲーム内の全アイテムから検索するか、カテゴリを選んでください。", "아직 직접 정한 아이템이 없습니다.\n입력하여 게임의 모든 아이템을 검색하거나 분류를 선택하세요.", "这里还没有你自己的物品。\n输入以搜索游戏中的所有物品，或选择一个类别。", "這裡還沒有你自己的物品。\n輸入以搜尋遊戲中的所有物品，或選擇一個類別。", "ยังไม่มีไอเท็มที่คุณเลือกเอง\nพิมพ์เพื่อค้นหาไอเท็มทั้งหมดในเกม หรือเลือกหมวดหมู่"},
    // AllCategories
    {"All categories", "Alle Kategorien", "Toutes les catégories", "Tutte le categorie", "Todas las categorías",
     "Todas as categorias", "Wszystkie kategorie", "Все категории", "Усі категорії", "Tüm kategoriler", "すべてのカテゴリ",
     "모든 분류", "所有类别", "所有類別", "ทุกหมวดหมู่"},
    // WholeCategory
    {"Whole category", "Ganze Kategorie", "Toute la catégorie", "Intera categoria", "Toda la categoría",
     "Categoria inteira", "Cała kategoria", "Вся категория", "Уся категорія", "Tüm kategori", "カテゴリ全体", "분류 전체",
     "整个类别", "整個類別", "ทั้งหมวดหมู่"},
    // Take
    {"Pick up", "Aufheben", "Ramasser", "Raccogli", "Recoger", "Pegar", "Zbieraj", "Подбирать", "Підбирати", "Topla", "拾う", "줍기", "拾取", "拾取", "เก็บ"},
    // Leave
    {"Skip", "Auslassen", "Ignorer", "Ignora", "Ignorar", "Ignorar", "Pomijaj", "Пропускать", "Пропускати", "Atla", "拾わない", "건너뛰기", "跳过", "略過", "ข้าม"},
    // AtLimit
    {"At the limit: not picked up", "Am Limit: bleibt liegen", "Limite atteinte : non ramassés", "Al limite: non raccolti", "En el límite: no se recoge", "No limite: não pegar", "Limit osiągnięty: niezbierane", "Лимит достигнут: не подбирается", "Ліміт досягнуто: не підбирається", "Limitte: toplanmaz", "上限に到達：拾わない", "한도 도달: 줍지 않음", "已达上限：不拾取", "已達上限：不拾取", "ถึงขีดจำกัดแล้ว: ไม่เก็บ"},
    // LimitReached
    {"At the limit", "Am Limit", "À la limite", "Al limite", "En el límite", "No limite", "Limit", "Лимит", "Ліміт", "Limitte", "上限到達", "한도 도달", "已达上限", "已達上限", "ถึงขีดจำกัด"},
    // Limit
    {"Limit", "Limit", "Limite", "Limite", "Límite", "Limite", "Limit", "Лимит", "Ліміт", "Sınır", "上限", "한도", "上限",
     "上限", "ขีดจำกัด"},
    // NoLimit
    {"No limit", "Kein Limit", "Sans limite", "Nessun limite", "Sin límite", "Sem limite", "Bez limitu",
     "Без лимита", "Без ліміту", "Sınırsız", "上限なし", "한도 없음", "无上限", "無上限", "ไม่จำกัด"},
    // YourLimit
    {"Your limit for every item", "Dein Limit pro Gegenstand", "Votre limite par objet", "Il tuo limite per ogni oggetto", "Tu límite por objeto", "Seu limite por item", "Twój limit na przedmiot", "Ваш лимит на предмет", "Ваш ліміт на предмет", "Her eşya için sınırın", "アイテムごとの上限", "아이템별 내 한도", "你对每种物品的上限", "你對每種物品的上限", "ขีดจำกัดต่อไอเท็มของคุณ"},
    // YouHave
    {"You have", "Du hast", "Vous avez", "Possiedi", "Tienes", "Você tem", "Masz", "У вас", "У вас", "Sende var",
     "所持数", "보유", "已拥有", "已擁有", "คุณมี"},
    // TakeShown
    {"Pick up all shown", "Gezeigte aufheben", "Ramasser ceux-ci", "Raccogli i mostrati", "Recoger estos", "Pegar estes", "Zbieraj widoczne", "Подбирать эти", "Підбирати ці", "Bunları topla", "すべて拾う", "모두 줍기", "拾取所有显示项", "拾取所有顯示項", "เก็บทั้งหมดที่แสดง"},
    // LeaveShown
    {"Skip all shown", "Gezeigte auslassen", "Ignorer ceux-ci", "Ignora i mostrati", "Ignorar estos", "Ignorar estes", "Pomijaj widoczne", "Пропускать эти", "Пропускати ці", "Bunları atla", "すべて拾わない", "모두 건너뛰기", "跳过所有显示项", "略過所有顯示項", "ข้ามทั้งหมดที่แสดง"},
    // ResetShown
    {"Reset shown", "Zurücksetzen", "Réinitialiser", "Ripristina i mostrati", "Restablecer estos", "Redefinir estes", "Resetuj widoczne", "Сбросить эти", "Скинути ці", "Bunları sıfırla", "すべてリセット", "모두 초기화", "重置显示项", "重置顯示項", "รีเซ็ตที่แสดง"},
    // Back (to the settings page)
    {"Back to Settings", "Zu den Einstellungen", "Vers les paramètres", "Alle impostazioni", "Volver a ajustes", "Voltar às opções", "Do ustawień", "К настройкам", "До налаштувань", "Ayarlara dön", "設定に戻る", "설정으로 돌아가기", "返回设置", "返回設定", "กลับไปที่การตั้งค่า"},
    // NothingFound
    {"No items found.", "Keine Gegenstände gefunden.", "Aucun objet trouvé.", "Nessun oggetto trovato.",
     "No se encontraron objetos.", "Nenhum item encontrado.", "Nie znaleziono przedmiotów.", "Предметы не найдены.",
     "Предметів не знайдено.", "Eşya bulunamadı.", "アイテムが見つかりません。", "아이템이 없습니다.", "未找到物品。", "找不到物品。", "ไม่พบไอเท็ม"},
    // UnknownItem
    {"Unknown item %u", "Unbekannter Gegenstand %u", "Objet inconnu %u", "Oggetto sconosciuto %u",
     "Objeto desconocido %u", "Item desconhecido %u", "Nieznany przedmiot %u", "Неизвестный предмет %u",
     "Невідомий предмет %u", "Bilinmeyen eşya %u", "不明なアイテム %u", "알 수 없는 아이템 %u", "未知物品 %u", "未知物品 %u",
     "ไอเท็มที่ไม่รู้จัก %u"},
    // GearLevel
    {"Lowest gear level", "Niedrigste Ausrüstungsstufe", "Niveau d'équipement minimal", "Livello minimo equipaggiamento", "Nivel mínimo del equipo", "Nível mínimo do equipamento", "Najniższy poziom ekwipunku", "Мин. уровень снаряжения", "Мін. рівень спорядження", "En düşük ekipman seviyesi", "装備の最低レベル", "장비 최저 레벨", "装备最低等级", "裝備最低等級", "เลเวลอุปกรณ์ต่ำสุด"},
    // Categories
    {"Categories", "Kategorien", "Catégories", "Categorie", "Categorías", "Categorias", "Kategorie", "Категории", "Категорії", "Kategoriler", "カテゴリ", "분류", "类别", "類別", "หมวดหมู่"},
    // AddCategory
    {"Add a category", "Kategorie hinzufügen", "Ajouter une catégorie", "Aggiungi una categoria", "Añadir una categoría", "Adicionar uma categoria", "Dodaj kategorię", "Добавить категорию", "Додати категорію", "Kategori ekle", "カテゴリを追加", "분류 추가", "添加类别", "新增類別", "เพิ่มหมวดหมู่"},
    // GearAny
    {"Gear of any level is picked up.",
     "Ausrüstung jeder Stufe wird aufgehoben.",
     "L'équipement de tout niveau est ramassé.",
     "Viene raccolto equipaggiamento di ogni livello.",
     "Se recoge equipo de cualquier nivel.",
     "Equipamento de qualquer nível é recolhido.",
     "Zbierany jest ekwipunek każdego poziomu.",
     "Подбирается снаряжение любого уровня.",
     "Підбирається спорядження будь-якого рівня.",
     "Her seviyeden ekipman toplanır.",
     "どのレベルの装備も拾います。",
     "모든 레벨의 장비를 줍습니다.",
     "任何等级的装备都会拾取。",
     "任何等級的裝備都會拾取。",
     "เก็บอุปกรณ์ทุกเลเวล"},
    // GearSalvaged
    {"Gear below this level is only picked up if your salvage settings turn it into runes. The rest stays there.",
     "Niedrigere Ausrüstung wird nur aufgehoben, wenn deine Zerlegen-Einstellungen sie in Runen verwandeln. Der Rest bleibt liegen.",
     "L'équipement en dessous n'est ramassé que si vos réglages de démantèlement le changent en runes. Le reste est laissé sur place.",
     "L'equipaggiamento inferiore viene raccolto solo se le tue impostazioni di riciclo lo trasformano in rune. Il resto rimane lì.",
     "El equipo inferior solo se recoge si tus ajustes de reciclaje lo convierten en runas. El resto se queda ahí.",
     "Equipamento inferior só é recolhido se as suas opções de reciclagem o transformarem em runas. O resto fica lá.",
     "Słabszy ekwipunek jest zbierany tylko, jeśli zgodnie z twoimi ustawieniami zostanie rozmontowany na runy. Reszta zostaje.",
     "Снаряжение ниже подбирается, только если ваши настройки разбора превратят его в руны. Остальное остаётся.",
     "Нижче спорядження підбирається, лише якщо налаштування розбору перетворять його на руни. Решта лишається.",
     "Daha düşük ekipman yalnızca parçalama ayarların onu rünlere çevirecekse toplanır. Gerisi yerinde kalır.",
     "これより低い装備は、回収の設定でルーンになるものだけを拾います。残りはそのままです。",
     "이보다 낮은 장비는 분해 설정에 따라 룬이 되는 것만 줍습니다. 나머지는 그대로 둡니다.",
     "低于此等级的装备，只有会按你的拆解设置变成符文时才拾取，其余留在原地。",
     "低於此等級的裝備，只有會依你的拆解設定變成符文時才拾取，其餘留在原地。",
     "อุปกรณ์ที่ต่ำกว่านี้จะเก็บเฉพาะชิ้นที่การตั้งค่าการย่อยจะเปลี่ยนเป็นรูน ที่เหลือทิ้งไว้ที่เดิม"},
    // GearLeft
    {"Gear below this level is left where it is.",
     "Ausrüstung unter dieser Stufe bleibt liegen.",
     "L'équipement en dessous de ce niveau est laissé sur place.",
     "L'equipaggiamento sotto questo livello rimane lì.",
     "El equipo por debajo de este nivel se queda ahí.",
     "Equipamento abaixo deste nível fica onde está.",
     "Ekwipunek poniżej tego poziomu zostaje na miejscu.",
     "Снаряжение ниже этого уровня остаётся на месте.",
     "Спорядження нижче цього рівня лишається на місці.",
     "Bu seviyenin altındaki ekipman yerinde kalır.",
     "このレベル未満の装備は拾いません。",
     "이 레벨보다 낮은 장비는 그대로 둡니다.",
     "低于此等级的装备会留在原地。",
     "低於此等級的裝備會留在原地。",
     "อุปกรณ์ที่ต่ำกว่าเลเวลนี้จะถูกทิ้งไว้ที่เดิม"},
    // Hint
    {"Limits count your backpack and the storage in all bases.",
     "Limits zählen deinen Rucksack und die Lager aller Basen.",
     "Les limites comptent votre sac et le stockage de toutes les bases.",
     "I limiti contano lo zaino e i depositi di tutte le basi.",
     "Los límites cuentan tu mochila y el almacén de todas las bases.",
     "Os limites contam sua mochila e o estoque de todas as bases.",
     "Limity liczą plecak i magazyny wszystkich baz.",
     "Лимиты учитывают рюкзак и хранилища всех баз.",
     "Ліміти враховують рюкзак і сховища всіх баз.",
     "Sınırlar sırt çantanı ve tüm üslerdeki depoları sayar.",
     "上限はバックパックと全拠点の保管庫の合計です。", "한도는 배낭과 모든 기지의 보관함을 합쳐 셉니다.",
     "上限计算背包和所有基地的储物。", "上限計算背包和所有基地的儲物。",
     "ขีดจำกัดนับรวมกระเป๋าและที่เก็บของในทุกฐาน"},
    // QuickOn
    {"Auto Loot: On", "Auto-Loot: An", "Butin automatique : activé", "Bottino automatico: sì",
     "Botín automático: sí", "Saque automático: ligado", "Automatyczne zbieranie: wł.", "Автосбор: вкл.",
     "Автозбирання: увімк.", "Otomatik toplama: açık", "自動回収：オン", "자동 획득: 켜짐", "自动拾取：开", "自動拾取：開",
     "เก็บอัตโนมัติ: เปิด"},
    // QuickOff
    {"Auto Loot: Off", "Auto-Loot: Aus", "Butin automatique : désactivé", "Bottino automatico: no",
     "Botín automático: no", "Saque automático: desligado", "Automatyczne zbieranie: wył.", "Автосбор: выкл.",
     "Автозбирання: вимк.", "Otomatik toplama: kapalı", "自動回収：オフ", "자동 획득: 꺼짐", "自动拾取：关", "自動拾取：關",
     "เก็บอัตโนมัติ: ปิด"},
    // Salvaged
    {"Salvaged", "Zerlegt", "Démantelé", "Riciclato", "Reciclado", "Reciclado", "Rozmontowano", "Разобрано", "Розібрано", "Parçalandı", "回収しました", "분해함", "已拆解", "已拆解", "ย่อยแล้ว"},
    // LevelIs
    {"Level %d", "Stufe %d", "Niveau %d", "Livello %d", "Nivel %d", "Nível %d", "Poziom %d", "Уровень %d", "Рівень %d", "Seviye %d", "レベル %d", "레벨 %d", "等级 %d", "等級 %d", "เลเวล %d"},
    // NotPicked
    {"Not picked up", "Nicht aufgehoben", "Non ramassé", "Non raccolto", "No recogido", "Não coletado", "Nie zebrano", "Не подобрано", "Не підібрано", "Toplanmadı", "拾いませんでした", "줍지 않음", "未拾取", "未拾取", "ไม่ได้เก็บ"},
    // Category0
    {"Customization", "Anpassung", "Personnalisation", "Personalizzazione", "Personalización", "Personalização",
     "Personalizacja", "Внешний вид", "Зовнішній вигляд", "Özelleştirme", "カスタマイズ", "꾸미기", "外观", "外觀", "ปรับแต่ง"},
    // Category1
    {"Armor", "Rüstung", "Armures", "Armature", "Armaduras", "Armaduras", "Zbroje", "Броня", "Броня", "Zırhlar", "防具", "방어구", "护甲", "護甲", "เกราะ"},
    // Category2
    {"Weapons", "Waffen", "Armes", "Armi", "Armas", "Armas", "Broń", "Оружие", "Зброя", "Silahlar", "武器", "무기", "武器",
     "武器", "อาวุธ"},
    // Category3
    {"Tools", "Werkzeuge", "Outils", "Attrezzi", "Herramientas", "Ferramentas", "Narzędzia", "Инструменты",
     "Інструменти", "Aletler", "道具", "도구", "工具", "工具", "เครื่องมือ"},
    // Category4
    {"Instruments", "Instrumente", "Instruments", "Strumenti musicali", "Instrumentos", "Instrumentos", "Instrumenty", "Муз. инструменты", "Муз. інструменти", "Enstrümanlar", "楽器", "악기", "乐器", "樂器", "เครื่องดนตรี"},
    // Category5
    {"Fishing rods", "Angelruten", "Cannes à pêche", "Canne da pesca", "Cañas de pescar", "Varas de pesca", "Wędki",
     "Удочки", "Вудки", "Oltalar", "釣り竿", "낚싯대", "钓竿", "釣竿", "คันเบ็ด"},
    // Category6
    {"Building", "Bauen", "Construction", "Costruzione", "Construcción", "Construção", "Budowanie", "Строительство", "Будівництво", "İnşa", "建築", "건축", "建造", "建造", "การก่อสร้าง"},
    // Category7
    {"Consumables", "Verbrauchsgüter", "Consommables", "Consumabili", "Consumibles", "Consumíveis", "Materiały zużywalne", "Расходники", "Витратні речі", "Sarf malzemeleri", "消耗品", "소모품", "消耗品", "消耗品", "ของใช้สิ้นเปลือง"},
    // Category8
    {"Ammo and spells", "Munition und Zauber", "Munitions et sorts", "Munizioni e magie", "Munición y hechizos", "Munição e feitiços", "Amunicja i czary", "Боеприпасы и чары", "Боєприпаси й чари", "Mühimmat ve büyüler", "弾薬と魔法", "탄약 및 주문", "弹药与法术", "彈藥與法術", "กระสุนและคาถา"},
    // Category9
    {"Materials", "Materialien", "Matériaux", "Materiali", "Materiales", "Materiais", "Materiały", "Материалы",
     "Матеріали", "Malzemeler", "素材", "재료", "材料", "材料", "วัสดุ"},
    // Category10
    {"Blueprints", "Baupläne", "Plans", "Progetti", "Planos", "Projetos", "Schematy", "Чертежи", "Креслення",
     "Taslaklar", "設計図", "설계도", "蓝图", "藍圖", "พิมพ์เขียว"},
    // Category11
    {"Currency", "Währung", "Monnaie", "Valuta", "Moneda", "Moeda", "Waluta", "Валюта", "Валюта", "Para birimi",
     "通貨", "화폐", "货币", "貨幣", "สกุลเงิน"},
    // Category12
    {"Collectibles", "Sammelobjekte", "Objets à collectionner", "Collezionabili", "Coleccionables", "Colecionáveis", "Kolekcjonerskie", "Коллекционное", "Колекційне", "Koleksiyon", "収集品", "수집품", "收藏品", "收藏品", "ของสะสม"},
    // Category13
    {"Animal food", "Tierfutter", "Nourriture animale", "Cibo per animali", "Comida para animales", "Comida para animais", "Karma dla zwierząt", "Корм для животных", "Корм для тварин", "Hayvan yemi", "動物の餌", "동물 먹이", "动物饲料", "動物飼料", "อาหารสัตว์"},
    // Category14
    {"Pet food", "Haustierfutter", "Nourriture pour familiers", "Cibo per compagni", "Comida para mascotas",
     "Comida para mascotes", "Karma dla pupili", "Корм для питомцев", "Корм для улюбленців", "Evcil hayvan maması",
     "ペットの餌", "펫 먹이", "宠物食物", "寵物食物", "อาหารสัตว์เลี้ยง"},
    // Category15
    {"Weapon gems", "Waffenedelsteine", "Gemmes d'arme", "Gemme per armi", "Gemas de arma", "Gemas de arma",
     "Klejnoty do broni", "Камни для оружия", "Камені для зброї", "Silah taşları", "武器の宝石", "무기 보석", "武器宝石", "武器寶石",
     "อัญมณีอาวุธ"},
    // Category16
    {"Color palettes", "Farbpaletten", "Palettes de couleurs", "Tavolozze di colori", "Paletas de colores",
     "Paletas de cores", "Palety kolorów", "Цветовые палитры", "Палітри кольорів", "Renk paletleri", "カラーパレット",
     "색상 팔레트", "调色板", "調色盤", "จานสี"},
    // KindBait
    {"Bait", "Köder", "Appâts", "Esche", "Cebos", "Iscas", "Przynęty", "Приманки", "Принади", "Yemler", "エサ", "미끼", "诱饵", "誘餌", "เหยื่อ"},
    // KindRings
    {"Rings", "Ringe", "Anneaux", "Anelli", "Anillos", "Anéis", "Pierścienie", "Кольца", "Персні", "Yüzükler", "指輪", "반지", "戒指", "戒指", "แหวน"},
    // KindShields
    {"Shields", "Schilde", "Boucliers", "Scudi", "Escudos", "Escudos", "Tarcze", "Щиты", "Щити", "Kalkanlar", "盾", "방패", "盾牌", "盾牌", "โล่"},
    // KindSeedlings
    {"Seedlings", "Setzlinge", "Semis", "Piantine", "Plantones", "Mudas", "Sadzonki", "Саженцы", "Саджанці", "Fideler", "苗", "모종", "幼苗", "幼苗", "ต้นกล้า"},
    // KindFood
    {"Food", "Essen", "Nourriture", "Cibo", "Comida", "Comida", "Jedzenie", "Еда", "Їжа", "Yiyecekler", "食べ物", "음식", "食物", "食物", "อาหาร"},
};

// Steam's language codes, by column.
const char* const kSteamCodes[kLangs] = {
    "english", "german", "french", "italian", "spanish", "brazilian", "polish", "russian", "ukrainian", "turkish",
    "japanese", "koreana", "schinese", "tchinese", "thai",
};

char g_override[32] = "";
int g_lang = 0;
bool g_decided = false;

int FromCode(const char* code)
{
    if (!code || !*code)
        return -1;
    for (int i = 0; i < kLangs; ++i)
        if (_stricmp(code, kSteamCodes[i]) == 0)
            return i;
    // Steam languages the game has no text for, mapped to the nearest one it does.
    if (_stricmp(code, "latam") == 0)
        return 4;
    if (_stricmp(code, "portuguese") == 0)
        return 5;
    return -1;
}

using SteamAppsFn = void* (*)();
using GameLanguageFn = const char* (*)(void* apps);

// The game's Steam language; null while Steam is not up yet.
const char* SteamGameLanguage()
{
    HMODULE steam = GetModuleHandleW(L"steam_api64.dll");
    if (!steam)
        return nullptr;
    auto apps = reinterpret_cast<SteamAppsFn>(GetProcAddress(steam, "SteamAPI_SteamApps_v009"));
    if (!apps)
        apps = reinterpret_cast<SteamAppsFn>(GetProcAddress(steam, "SteamAPI_SteamApps_v008"));
    auto language = reinterpret_cast<GameLanguageFn>(GetProcAddress(steam, "SteamAPI_ISteamApps_GetCurrentGameLanguage"));
    if (!apps || !language)
        return nullptr;
    void* a = apps();
    return a ? language(a) : nullptr;
}

void Decide()
{
    if (g_decided)
        return;
    int forced = FromCode(g_override);
    if (forced >= 0) {
        g_lang = forced;
        g_decided = true;
        Log("language: %s (autoloot.ini)", kSteamCodes[g_lang]);
        return;
    }
    const char* steam = SteamGameLanguage();
    if (!steam)
        return; // ask again next time
    int fromSteam = FromCode(steam);
    g_lang = fromSteam >= 0 ? fromSteam : 0;
    g_decided = true;
    Log("language: %s (game: %s)", kSteamCodes[g_lang], steam);
}

} // namespace

void SetOverride(const char* code)
{
    strncpy_s(g_override, code ? code : "", _TRUNCATE);
    g_decided = false;
    if (*g_override && _stricmp(g_override, "auto") != 0 && FromCode(g_override) < 0)
        Log("language: '%s' in autoloot.ini is not a language; following the game", g_override);
}

const char* T(Str s)
{
    Decide();
    const Row& row = kTable[static_cast<int>(s)];
    const char* text = row[g_lang];
    return text && *text ? text : row[0];
}

bool Decided()
{
    return g_decided;
}

} // namespace lang
