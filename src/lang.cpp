// Languages in Enshrouded's order: English, German, French, Italian, Spanish, Portuguese (Brazil),
// Polish, Russian, Ukrainian, Turkish, Japanese, Korean, Simplified Chinese, Traditional Chinese,
// Thai.
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include "lang.h"
#include "log.h"

namespace lang {
namespace {

constexpr int kLangs = greeneye::gamelang::kLanguages;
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
    // RowFinds
    {"Quest Finds", "Questfunde", "Objets de quête", "Oggetti missione", "Objetos de misión", "Itens de missão", "Rzeczy z zadań", "Предметы заданий", "Предмети завдань", "Görev buluntuları", "クエスト品", "퀘스트 물품", "任务物品", "任務物品", "ของภารกิจ"},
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
    // ChestsOutside
    {"Not in Halls",
     "Nicht in Hallen",
     "Sauf Salles creuses",
     "Non nelle Sale",
     "No en las Salas",
     "Não nos Salões",
     "Bez Grobowców",
     "Кроме залов",
     "Крім залів",
     "Salonlar hariç",
     "広間以外",
     "굴 제외",
     "礼堂除外",
     "禮堂除外",
     "ยกเว้นโถงร้าง"},
    // ChestsSight
    {"In Sight", "In Sicht", "En vue", "In vista", "A la vista", "À vista", "W zasięgu wzroku", "В поле зрения", "У полі зору", "Görünenler", "見える範囲", "보이는 것만", "仅可见", "僅可見", "ที่มองเห็น"},
    // BasesSimilar
    {"Harvest Similar", "Gleiche ernten", "Récolte similaire", "Raccolta simile", "Cosechar iguales", "Colher iguais", "Zbiór podobnych", "Сбор похожих", "Збір схожих", "Benzerlerini topla", "同種を収穫", "같은 작물 수확", "采集同类", "採集同類", "เก็บชนิดเดียวกัน"},
    // SalvageAll
    {"Backpack Too", "Auch Rucksack", "Sac compris", "Anche zaino", "También mochila", "Mochila também", "Plecak też", "И рюкзак", "І рюкзак", "Çanta da dahil", "バックパックも", "배낭도 포함", "背包也拆", "背包也拆", "รวมกระเป๋า"},
    // TamingToo
    {"While Taming Too", "Auch beim Zähmen", "Domptage compris", "Anche nel domare", "También al domar", "Também ao domar", "Też przy oswajaniu", "И при приручении", "І при прирученні", "Evcilleştirirken de", "飼いならし中も", "길들일 때도", "驯服时也拾取", "馴服時也拾取", "ตอนฝึกสัตว์ด้วย"},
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
     "เปิดหรือปิด\u200bระหว่างเล่น"},
    // MarkTip
    {"On an item in your backpack: auto loot leaves it, or takes it again",
     "Auf einem Gegenstand im Rucksack: Auto-Loot lässt ihn liegen oder nimmt ihn wieder",
     "Sur un objet du sac à dos : le butin automatique le laisse, ou le reprend",
     "Su un oggetto nello zaino: il bottino automatico lo lascia o lo riprende",
     "Sobre un objeto de la mochila: el botín automático lo deja o vuelve a tomarlo",
     "Sobre um item da mochila: o saque automático o deixa ou volta a pegá-lo",
     "Na przedmiocie w plecaku: auto-zbieranie go zostawia albo znów zabiera",
     "На предмете в рюкзаке: автосбор его оставляет или снова берёт",
     "На предметі в рюкзаку: автозбирання його лишає або знову бере",
     "Sırt çantandaki bir eşyada: otomatik toplama onu bırakır ya da yeniden alır",
     "バックパックのアイテム上で押すと、自動回収から外す、または戻す",
     "배낭의 아이템 위에서 누르면 자동 획득에서 빼거나 다시 넣습니다",
     "对准背包中的物品按下：自动拾取不再拿它，再按一次恢复",
     "對準背包中的物品按下：自動拾取不再拿它，再按一次恢復",
     "บนไอเท็ม\u200bในกระเป๋า: \u200bให้การเก็บอัตโนมัติ\u200bเว้นไว้ \u200bหรือเก็บอีกครั้ง"},
    // HelpMine
    {"-Nothing is picked up for you.\n+Picks up what lies around you, so you don't have to. The settings below say what it takes, and from how far away.",
     "-Nichts wird für dich aufgehoben.\n+Hebt auf, was um dich herum liegt, damit du es nicht musst. Die Einstellungen darunter legen fest, was und aus welcher Entfernung.",
     "-Rien n'est ramassé pour vous.\n+Ramasse pour vous ce qui se trouve autour de vous. Les réglages ci-dessous disent quoi prendre, et jusqu'où.",
     "-Non raccoglie nulla per te.\n+Raccoglie per te ciò che hai intorno. Le impostazioni qui sotto dicono cosa prendere e da quanto lontano.",
     "-No recoge nada por ti.\n+Recoge por ti lo que hay a tu alrededor. Los ajustes de abajo dicen qué recoge y desde qué distancia.",
     "-Nada é pego para você.\n+Pega para você o que está ao seu redor. As opções abaixo dizem o que pegar e de que distância.",
     "-Nic nie jest zbierane za ciebie.\n+Zbiera za ciebie to, co leży wokół. Ustawienia poniżej określają, co zbiera i z jakiej odległości.",
     "-Ничего за вас не подбирает.\n+Подбирает за вас всё, что лежит вокруг. Настройки ниже решают, что брать и с какого расстояния.",
     "-Нічого за вас не підбирає.\n+Підбирає за вас усе, що лежить навколо. Налаштування нижче визначають, що брати і з якої відстані.",
     "-Senin yerine hiçbir şey toplamaz.\n+Çevrendekileri senin yerine toplar. Aşağıdaki ayarlar neyi, ne kadar uzaktan alacağını belirler.",
     "-何も自動では拾いません。\n+周りにあるものを自動で拾います。何をどの距離から拾うかは、下の設定で決められます。",
     "-아무것도 대신 줍지 않습니다.\n+주변에 있는 것을 대신 주워 줍니다. 무엇을 얼마나 멀리서 주울지는 아래 설정에서 정합니다.",
     "-不会自动拾取任何东西。\n+自动拾取你周围的东西。下面的设置决定拾取什么、从多远拾取。",
     "-不會自動拾取任何東西。\n+自動拾取你周圍的東西。下面的設定決定拾取什麼、從多遠拾取。",
     "-ไม่เก็บอะไรให้คุณ\n+เก็บของรอบตัวให้คุณเอง การตั้งค่าด้านล่าง\u200bกำหนดว่าจะเก็บอะไร และจากระยะไกลแค่ไหน"},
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
    {"-Items on the ground stay there.\n+Picks up items lying on the ground, such as what defeated enemies drop.",
     "-Gegenstände am Boden bleiben liegen.\n+Hebt Gegenstände vom Boden auf, etwa was besiegte Gegner fallen lassen.",
     "-Les objets au sol y restent.\n+Ramasse les objets au sol, comme ceux que laissent tomber les ennemis vaincus.",
     "-Gli oggetti a terra restano lì.\n+Raccoglie gli oggetti a terra, come quelli lasciati dai nemici sconfitti.",
     "-Los objetos del suelo se quedan ahí.\n+Recoge los objetos del suelo, como los que sueltan los enemigos derrotados.",
     "-Os itens no chão ficam onde estão.\n+Pega os itens no chão, como os que inimigos derrotados deixam cair.",
     "-Przedmioty na ziemi zostają tam, gdzie leżą.\n+Zbiera przedmioty z ziemi, na przykład to, co upuszczają pokonani wrogowie.",
     "-Предметы на земле остаются лежать.\n+Подбирает предметы с земли, например то, что роняют побеждённые враги.",
     "-Предмети на землі лишаються лежати.\n+Підбирає предмети із землі, наприклад те, що впускають переможені вороги.",
     "-Yerdeki eşyalar yerinde kalır.\n+Yerdeki eşyaları toplar, örneğin yenilen düşmanların düşürdüklerini.",
     "-地面のアイテムはそのまま残します。\n+倒した敵が落としたものなど、地面に落ちているアイテムを拾います。",
     "-바닥의 아이템은 그대로 둡니다.\n+쓰러뜨린 적이 떨어뜨린 것처럼 바닥에 놓인 아이템을 줍습니다.",
     "-地上的物品会留在原地。\n+拾取掉在地上的物品，例如被击败的敌人掉落的东西。",
     "-地上的物品會留在原地。\n+拾取掉在地上的物品，例如被擊敗的敵人掉落的東西。",
     "-ปล่อยของที่ตกพื้นไว้ที่เดิม\n+เก็บไอเท็มที่ตกอยู่บนพื้น เช่น\u200b ของที่ศัตรูที่ถูกปราบทำตก"},
    // HelpCorpses
    {"-You search defeated enemies yourself.\n+Searches defeated enemies for you, just as pressing E does, and takes special items too.",
     "-Du durchsuchst besiegte Gegner selbst.\n+Durchsucht besiegte Gegner für dich, genau wie mit E, und nimmt auch besondere Gegenstände mit.",
     "-Vous fouillez vous-même les ennemis vaincus.\n+Fouille les ennemis vaincus à votre place, comme avec E, et prend aussi les objets spéciaux.",
     "-Perquisisci tu i nemici sconfitti.\n+Perquisisce per te i nemici sconfitti, come premendo E, e prende anche gli oggetti speciali.",
     "-Registras tú a los enemigos derrotados.\n+Registra por ti a los enemigos derrotados, igual que con E, y recoge también los objetos especiales.",
     "-Você mesmo vasculha os inimigos derrotados.\n+Vasculha os inimigos derrotados por você, como ao apertar E, e pega também os itens especiais.",
     "-Pokonanych wrogów przeszukujesz samodzielnie.\n+Przeszukuje za ciebie pokonanych wrogów, tak jak klawisz E, i zabiera też przedmioty specjalne.",
     "-Побеждённых врагов вы обыскиваете сами.\n+Обыскивает за вас побеждённых врагов, как при нажатии E, и забирает и особые предметы.",
     "-Переможених ворогів ви обшукуєте самі.\n+Обшукує за вас переможених ворогів, як і клавіша E, і забирає й особливі предмети.",
     "-Yenilen düşmanları kendin ararsın.\n+Yenilen düşmanları, E'ye basmışsın gibi, senin yerine arar ve özel eşyaları da alır.",
     "-倒した敵は自分で調べます。\n+E を押したときと同じように倒した敵を調べ、特別なアイテムも回収します。",
     "-쓰러뜨린 적은 직접 조사해야 합니다.\n+E를 누른 것처럼 쓰러뜨린 적을 대신 뒤져 특별한 아이템까지 가져옵니다.",
     "-被击败的敌人由你自己搜索。\n+像按 E 一样替你搜索被击败的敌人，特殊物品也会一并拿走。",
     "-被擊敗的敵人由你自己搜索。\n+像按 E 一樣替你搜索被擊敗的敵人，特殊物品也會一併拿走。",
     "-คุณค้นศัตรูที่ถูกปราบเอง\n+ค้นศัตรูที่ถูกปราบให้คุณเหมือนกด E และเก็บไอเท็มพิเศษด้วย"},
    // HelpHarvest
    {"-Plants and crops stay where they are.\n+Picks wild plants, and your crops once they are fully grown.\nYoung ones stay in the ground, and so does everything that needs a tool. Wasp nests are broken open for their honey and wax.",
     "-Pflanzen und Feldfrüchte bleiben stehen.\n+Nimmt wilde Pflanzen und deine Feldfrüchte, sobald sie ausgewachsen sind.\nJunge bleiben stehen, ebenso alles, wofür man ein Werkzeug braucht. Wespennester werden für Honig und Wachs aufgebrochen.",
     "-Les plantes et les cultures restent en place.\n+Cueille les plantes sauvages, et vos cultures une fois mûres.\nLes jeunes restent en terre, comme tout ce qui demande un outil. Les nids de guêpes sont ouverts pour leur miel et leur cire.",
     "-Piante e colture restano dove sono.\n+Raccoglie piante selvatiche e le tue colture una volta mature.\nQuelle giovani restano nel terreno, come tutto ciò che richiede un attrezzo. I nidi di vespe vengono aperti per miele e cera.",
     "-Las plantas y los cultivos se quedan donde están.\n+Recoge plantas silvestres y tus cultivos cuando están maduros.\nLos jóvenes se quedan en la tierra, igual que todo lo que necesita una herramienta. Los nidos de avispas se rompen para sacar miel y cera.",
     "-Plantas e plantações ficam onde estão.\n+Colhe plantas silvestres e suas plantações quando estão maduras.\nAs jovens ficam na terra, assim como tudo que exige ferramenta. Ninhos de vespas são quebrados para tirar mel e cera.",
     "-Rośliny i uprawy zostają na miejscu.\n+Zbiera dzikie rośliny oraz twoje uprawy, gdy w pełni dojrzeją.\nMłode zostają w ziemi, tak jak wszystko, co wymaga narzędzia. Gniazda os są rozbijane dla miodu i wosku.",
     "-Растения и посевы остаются на месте.\n+Собирает дикие растения и ваши посевы, когда они полностью созреют.\nМолодые остаются в земле, как и всё, для чего нужен инструмент. Осиные гнёзда разбиваются ради мёда и воска.",
     "-Рослини й посіви лишаються на місці.\n+Збирає дикі рослини та ваші посіви, коли вони повністю дозріють.\nМолоді лишаються в землі, як і все, для чого потрібен інструмент. Осині гнізда розбиваються заради меду й воску.",
     "-Bitkiler ve ekinler yerinde kalır.\n+Yabani bitkileri ve tamamen büyüdüğünde ekinlerini toplar.\nKörpe olanlar toprakta kalır, alet gerektiren her şey de öyle. Yaban arısı yuvaları bal ve bal mumu için kırılır.",
     "-植物と作物はそのまま残します。\n+野生の植物と、育ちきった作物を収穫します。\n育ちかけのものや、道具が必要なものはそのまま残します。ハチの巣は壊して、ハチミツとワックスを取ります。",
     "-식물과 작물은 그대로 둡니다.\n+야생 식물과 다 자란 작물을 수확합니다.\n덜 자란 것과 도구가 필요한 것은 그대로 둡니다. 말벌집은 부수어 꿀과 밀랍을 얻습니다.",
     "-植物和作物会留在原地。\n+采集野生植物，以及完全成熟的作物。\n未成熟的和需要工具的都会留在原地。黄蜂巢会被打破，以取得蜂蜜和蜡。",
     "-植物和作物會留在原地。\n+採集野生植物，以及完全成熟的作物。\n未成熟的和需要工具的都會留在原地。黃蜂巢會被打破，以取得蜂蜜和蜂蠟。",
     "-ปล่อยพืชและพืชผลไว้ที่เดิม\n+เก็บพืชป่า และพืชผลของคุณ\u200bเมื่อโตเต็มที่แล้ว\nต้นอ่อนและสิ่งที่ต้องใช้เครื่องมือ\u200bจะถูกปล่อยไว้ รังต่อจะถูกทุบ\u200bเพื่อเอาน้ำผึ้ง\u200bและขี้ผึ้ง"},
    // HelpBosses
    {"-Leaves the loot of bosses and elites to you.\n+Takes the loot of bosses and elites too.",
     "-Überlässt dir die Beute von Bossen und Elitegegnern.\n+Nimmt auch die Beute von Bossen und Elitegegnern.",
     "-Vous laisse le butin des boss et des élites.\n+Prend aussi le butin des boss et des élites.",
     "-Lascia a te il bottino di boss ed élite.\n+Prende anche il bottino di boss ed élite.",
     "-Te deja a ti el botín de jefes y élites.\n+Recoge también el botín de jefes y élites.",
     "-Deixa para você o saque de chefes e elites.\n+Pega também o saque de chefes e elites.",
     "-Zostawia ci łupy bossów i elit.\n+Zabiera też łupy bossów i elit.",
     "-Оставляет вам добычу боссов и элиты.\n+Забирает и добычу боссов и элиты.",
     "-Лишає вам здобич босів та еліти.\n+Забирає й здобич босів та еліти.",
     "-Patronların ve elitlerin ganimetini sana bırakır.\n+Patronların ve elitlerin ganimetini de alır.",
     "-ボスと精鋭の戦利品はあなたに残します。\n+ボスと精鋭の戦利品も回収します。",
     "-보스와 정예의 전리품은 직접 열도록 남겨 둡니다.\n+보스와 정예의 전리품도 가져옵니다.",
     "-把首领与精英的战利品留给你自己打开。\n+也会拿走首领与精英的战利品。",
     "-把首領與精英的戰利品留給你自己打開。\n+也會拿走首領與精英的戰利品。",
     "-เหลือของจากบอสและอีลิท\u200bไว้ให้คุณ\n+เก็บของจากบอสและอีลิทด้วย"},
    // HelpBases
    {"-Leaves everything inside bases alone, such as your farm.\n~When you harvest a plant by hand, all ripe ones of the same kind within your radius are harvested too, even with Harvestables off. The same goes for milk, eggs and wool from tame animals. Everything else stays as it is. Your item list and limits apply.\n+Works inside bases too.",
     "-Lässt in Basen alles in Ruhe, etwa deine Felder.\n~Erntest du eine Pflanze von Hand, werden alle reifen derselben Art in deinem Radius mitgeerntet, auch wenn Erntbares aus ist. Genauso bei Milch, Eiern und Wolle von zahmen Tieren. Alles andere bleibt in Ruhe. Deine Liste und deine Limits gelten.\n+Arbeitet auch in Basen.",
     "-Laisse tout en place dans les bases, comme votre ferme.\n~Quand vous récoltez une plante à la main, toutes les plantes mûres de la même espèce dans votre rayon sont récoltées aussi, même si Récoltes est désactivé. Il en va de même pour le lait, les œufs et la laine des animaux apprivoisés. Le reste ne bouge pas. Votre liste et vos limites s'appliquent.\n+Fonctionne aussi dans les bases.",
     "-Nelle basi lascia tutto com'è, per esempio i tuoi campi.\n~Quando raccogli una pianta a mano, vengono raccolte anche tutte quelle mature dello stesso tipo nel tuo raggio, anche se Raccolti è disattivato. Lo stesso vale per latte, uova e lana degli animali addomesticati. Il resto rimane com'è. Valgono la tua lista e i tuoi limiti.\n+Funziona anche nelle basi.",
     "-No toca nada dentro de las bases, como tu granja.\n~Cuando cosechas una planta a mano, también se cosechan todas las maduras del mismo tipo dentro de tu radio, aunque Cosechables esté desactivado. Lo mismo vale para la leche, los huevos y la lana de los animales domesticados. Lo demás queda como está. Se aplican tu lista y tus límites.\n+Funciona también dentro de las bases.",
     "-Não mexe em nada dentro das bases, como na sua fazenda.\n~Quando você colhe uma planta à mão, todas as maduras do mesmo tipo no seu raio também são colhidas, mesmo com Colheitas desativado. O mesmo vale para leite, ovos e lã de animais domesticados. O resto fica como está. Sua lista e seus limites valem.\n+Funciona também dentro das bases.",
     "-Niczego nie rusza w bazach, na przykład twojej farmy.\n~Gdy zbierzesz roślinę ręcznie, zebrane zostaną też wszystkie dojrzałe tego samego gatunku w twoim zasięgu, nawet gdy Zbiory są wyłączone. To samo dotyczy mleka, jajek i wełny oswojonych zwierząt. Reszta zostaje nietknięta. Obowiązują twoja lista i limity.\n+Działa też w bazach.",
     "-На базах ничего не трогает, например вашу ферму.\n~Когда вы собираете растение вручную, собираются и все созревшие растения того же вида в вашем радиусе, даже если настройка Растения выключена. То же касается молока, яиц и шерсти прирученных животных. Остальное остаётся на месте. Действуют ваш список и лимиты.\n+Работает и на базах.",
     "-На базах нічого не чіпає, наприклад вашу ферму.\n~Коли ви збираєте рослину вручну, збираються й усі дозрілі рослини того самого виду у вашому радіусі, навіть якщо налаштування Рослини вимкнено. Те саме стосується молока, яєць і вовни приручених тварин. Решта лишається на місці. Діють ваш список і ліміти.\n+Працює і на базах.",
     "-Üslerin içindeki hiçbir şeye, örneğin çiftliğine, dokunmaz.\n~Bir bitkiyi elinle hasat ettiğinde, yarıçapındaki aynı türden bütün olgun bitkiler de hasat edilir, Hasat kapalı olsa bile. Evcil hayvanlardan alınan süt, yumurta ve yün için de aynısı geçerlidir. Geri kalan her şey yerinde kalır. Listen ve limitlerin geçerlidir.\n+Üslerin içinde de çalışır.",
     "-畑など、拠点の中のものには触れません。\n~植物を手で収穫すると、範囲内にある同じ種類の育ちきったものもすべて収穫します。収穫物がオフでも働きます。飼いならした動物のミルク、タマゴ、羊毛も同じです。ほかのものには触れません。リストと上限も適用されます。\n+拠点の中でも回収します。",
     "-농장처럼 기지 안에 있는 것은 건드리지 않습니다.\n~식물을 직접 수확하면 범위 안에 있는 같은 종류의 다 자란 식물도 모두 수확합니다. 수확물이 꺼져 있어도 작동합니다. 길들인 동물의 우유, 알, 털도 마찬가지입니다. 나머지는 건드리지 않습니다. 목록과 한도가 적용됩니다.\n+기지 안에서도 작동합니다.",
     "-基地里的一切（例如你的农场）都不会被动。\n~当你亲手采集一株植物时，范围内所有同类的成熟植物也会一并采集，即使可采集物已关闭。驯服动物的奶、蛋和毛料也是如此。其他一切都不会被动。清单和上限依然有效。\n+在基地内也会拾取。",
     "-基地裡的一切（例如你的農場）都不會被動。\n~當你親手採集一株植物時，範圍內所有同類的成熟植物也會一併採集，即使可採集物已關閉。馴服動物的鮮奶、蛋和毛料也是如此。其他一切都不會被動。清單和上限依然有效。\n+在基地內也會拾取。",
     "-ไม่แตะต้องสิ่งใดในฐาน เช่น ฟาร์มของคุณ\n~เมื่อคุณเก็บพืชด้วยมือ\u200bพืชชนิดเดียวกันที่โตเต็มที่\u200bในรัศมีของคุณ\u200bจะถูกเก็บด้วย\u200bแม้ปิดพืชที่เก็บได้ไว้ นม ไข่ และขนสัตว์\u200bจากสัตว์ที่ฝึกแล้ว\u200bก็เช่นกัน สิ่งอื่นจะไม่ถูกแตะต้อง รายการและขีดจำกัดของคุณ\u200bยังมีผล\n+ทำงานในฐานด้วย"},
    // HelpChests
    {"-Chests stay shut. You open them yourself.\n~Opens the chests within your radius, but leaves those in the Hollow Halls to you.\n+Opens the chests within your radius, in the Hollow Halls too.\nTakes only what your item list and limits allow. Trapped chests are opened too, which sets off the trap. One that needs a lockpick is opened if you carry one, which uses it up. Other locked chests and your own storage stay shut.",
     "-Truhen bleiben zu. Du öffnest sie selbst.\n~Öffnet die Truhen in deinem Radius, überlässt dir aber die in den Hallen der Erloschenen.\n+Öffnet die Truhen in deinem Radius, auch in den Hallen der Erloschenen.\nNimmt nur, was deine Liste und deine Limits zulassen. Auch Truhen mit Fallen werden geöffnet, was die Falle auslöst. Braucht eine einen Dietrich, wird deiner dafür verbraucht. Andere verschlossene Truhen und deine eigenen Lager bleiben zu.",
     "-Les coffres restent fermés. Vous les ouvrez vous-même.\n~Ouvre les coffres dans votre rayon, mais vous laisse ceux des Salles creuses.\n+Ouvre les coffres dans votre rayon, y compris dans les Salles creuses.\nNe prend que ce que votre liste et vos limites permettent. Les coffres piégés sont ouverts aussi, ce qui déclenche le piège. Si un crochet est nécessaire, l'un des vôtres est utilisé. Les autres coffres verrouillés et vos propres coffres restent fermés.",
     "-I forzieri restano chiusi. Li apri tu.\n~Apre i forzieri nel tuo raggio, ma lascia a te quelli nelle Sale del vuoto.\n+Apre i forzieri nel tuo raggio, anche nelle Sale del vuoto.\nPrende solo ciò che lista e limiti consentono. Apre anche quelli con trappole, facendole scattare. Se serve un grimaldello, ne consuma uno dei tuoi. Gli altri chiusi a chiave e i tuoi contenitori restano chiusi.",
     "-Los cofres quedan cerrados. Los abres tú.\n~Abre los cofres dentro de tu radio, pero te deja los de las Salas de los Huecos.\n+Abre los cofres dentro de tu radio, también en las Salas de los Huecos.\nSolo toma lo que permiten tu lista y tus límites. También abre los que tienen trampas, y eso las activa. Si hace falta una ganzúa, gasta una de las tuyas. Los demás cofres cerrados y los tuyos no se abren.",
     "-Os baús ficam fechados. Você mesmo os abre.\n~Abre os baús dentro do seu raio, mas deixa para você os dos Salões Ocos.\n+Abre os baús dentro do seu raio, também nos Salões Ocos.\nPega só o que sua lista e seus limites permitem. Baús com armadilha também são abertos, o que aciona a armadilha. Se for preciso uma gazua, uma das suas é gasta. Outros baús trancados e os seus próprios ficam fechados.",
     "-Skrzynie pozostają zamknięte. Otwierasz je samodzielnie.\n~Otwiera skrzynie w twoim zasięgu, ale te w Głuchych Grobowcach zostawia tobie.\n+Otwiera skrzynie w twoim zasięgu, także w Głuchych Grobowcach.\nZabiera tylko to, na co pozwalają lista i limity. Otwiera też skrzynie z pułapkami, co uruchamia pułapkę. Jeśli potrzebny jest wytrych, zużywa jeden z twoich. Inne zamknięte oraz twoje własne skrzynie pozostają zamknięte.",
     "-Сундуки остаются закрытыми. Вы открываете их сами.\n~Открывает сундуки в вашем радиусе, но сундуки в Залах умертвий оставляет вам.\n+Открывает сундуки в вашем радиусе, в том числе в Залах умертвий.\nБерёт только то, что разрешают список и лимиты. Сундуки с ловушками тоже открываются, и ловушка срабатывает. Если нужна отмычка, тратится одна из ваших. Другие запертые и ваши собственные сундуки не открываются.",
     "-Скрині лишаються зачиненими. Ви відкриваєте їх самі.\n~Відкриває скрині у вашому радіусі, але скрині в Залах пустотілих лишає вам.\n+Відкриває скрині у вашому радіусі, зокрема в Залах пустотілих.\nБере лише те, що дозволяють список і ліміти. Скрині з пастками теж відкриваються, і пастка спрацьовує. Якщо потрібна відмичка, витрачається одна з ваших. Інші замкнені та ваші власні скрині не відкриваються.",
     "-Sandıklar kapalı kalır. Onları kendin açarsın.\n~Yarıçapındaki sandıkları açar, ama Kof Salonlar'dakileri sana bırakır.\n+Yarıçapındaki sandıkları açar, Kof Salonlar'dakiler dahil.\nYalnızca listenin ve limitlerinin izin verdiklerini alır. Tuzaklı sandıklar da açılır ve bu, tuzağı tetikler. Maymuncuk gerekiyorsa seninkilerden biri harcanır. Diğer kilitli sandıklar ve kendi sandıkların açılmaz.",
     "-宝箱は自分で開けます。\n~範囲内の宝箱を開けますが、虚ろの広間の宝箱は残しておきます。\n+虚ろの広間も含め、範囲内の宝箱を開けます。\nリストと上限に合うものだけを取ります。罠のある宝箱も開け、その罠が作動します。ピッキング用具が必要な宝箱は、持っていれば1つ使って開けます。それ以外の鍵のかかった宝箱と自分の収納箱は開けません。",
     "-상자를 열지 않습니다. 직접 열어야 합니다.\n~범위 안의 상자를 열지만 텅 빈 굴의 상자는 남겨 둡니다.\n+텅 빈 굴을 포함해 범위 안의 상자를 엽니다.\n목록과 한도에 맞는 것만 가져옵니다. 함정이 있는 상자도 열며, 이때 함정이 작동합니다. 자물쇠따개가 필요한 상자는 갖고 있으면 하나를 써서 엽니다. 그 밖의 잠긴 상자와 내 보관함은 열지 않습니다.",
     "-宝箱不会打开，由你自己开启。\n~打开你范围内的宝箱，但把空荡礼堂里的留给你。\n+打开你范围内的宝箱，包括空荡礼堂里的。\n只取清单和上限允许的物品。带陷阱的宝箱也会打开，并会触发陷阱。需要开锁器的宝箱，若你带着就会消耗一个来打开。其他上锁的宝箱和你自己的储物箱不会打开。",
     "-寶箱不會打開，由你自己開啟。\n~打開你範圍內的寶箱，但把空蕩禮堂裡的留給你。\n+打開你範圍內的寶箱，包括空蕩禮堂裡的。\n只取清單和上限允許的物品。帶陷阱的寶箱也會打開，並會觸發陷阱。需要撬鎖工具的寶箱，若你帶著就會消耗一個來打開。其他上鎖的寶箱和你自己的儲物箱不會打開。",
     "-ไม่เปิดหีบ คุณเปิดเอง\n~เปิดหีบที่อยู่ในรัศมีของคุณ\u200bแต่เหลือหีบในโถงร้าง\u200bไว้ให้คุณ\n+เปิดหีบที่อยู่ในรัศมีของคุณ\u200bรวมถึงในโถงร้าง\nหยิบเฉพาะของที่รายการ\u200bและขีดจำกัดของคุณอนุญาต หีบที่มีกับดัก\u200bก็จะถูกเปิดด้วย\u200bและกับดักจะทำงาน หีบที่ต้องใช้\u200bที่สะเดาะกุญแจ\u200bจะถูกเปิดโดยใช้ของคุณหนึ่งชิ้น \u200bหีบล็อกอื่น ๆ \u200bและหีบเก็บของของคุณ\u200bจะไม่ถูกเปิด"},
    // HelpBreak
    {"-Nothing is smashed.\n+Smashes barrels, crates, jars and furniture within your radius and picks up what falls out, if your item list and limits allow it.\nNothing in or near a base is touched, not even an abandoned one. Whatever a chest or something else you can use stands on stays whole.",
     "-Nichts wird zerschlagen.\n+Zerschlägt Fässer, Kisten, Krüge und Möbel in deinem Radius und hebt auf, was herausfällt, wenn Liste und Limits es zulassen.\nIn und nahe bei Basen bleibt alles heil, auch bei aufgegebenen. Ebenso alles, worauf eine Truhe oder etwas anderes Benutzbares steht.",
     "-Rien n'est brisé.\n+Brise les tonneaux, caisses, jarres et meubles dans votre rayon et ramasse ce qui en tombe, si votre liste et vos limites le permettent.\nRien n'est touché dans une base ni à côté, même abandonnée. Ce qui porte un coffre ou un autre objet utilisable reste intact.",
     "-Non rompe nulla.\n+Rompe barili, casse, giare e mobili nel tuo raggio e raccoglie ciò che ne cade, se lista e limiti lo consentono.\nNon tocca nulla dentro o vicino a una base, nemmeno se abbandonata. Resta intatto anche ciò che regge un forziere o un altro oggetto utilizzabile.",
     "-No rompe nada.\n+Rompe barriles, cajas, tinajas y muebles dentro de tu radio y recoge lo que cae, si tu lista y tus límites lo permiten.\nNo toca nada dentro ni cerca de una base, aunque esté abandonada. Tampoco lo que sostiene un cofre u otro objeto utilizable.",
     "-Nada é quebrado.\n+Quebra barris, caixotes, jarros e móveis dentro do seu raio e pega o que cai, se sua lista e seus limites permitirem.\nNada é tocado dentro ou perto de uma base, mesmo abandonada. O que sustenta um baú ou outro objeto utilizável também fica inteiro.",
     "-Niczego nie rozbija.\n+Rozbija beczki, skrzynki, dzbany i meble w twoim zasięgu i podnosi to, co z nich wypadnie, jeśli pozwalają na to lista i limity.\nNiczego nie rusza w bazach ani tuż obok, także opuszczonych. Zostawia też to, na czym stoi skrzynia lub inny obiekt, którego można użyć.",
     "-Ничего не разбивает.\n+Разбивает бочки, ящики, кувшины и мебель в вашем радиусе и подбирает то, что выпало, если это разрешают список и лимиты.\nНа базах и рядом с ними ничего не трогает, даже на заброшенных. Не трогает и то, на чём стоит сундук или другой предмет, который можно использовать.",
     "-Нічого не розбиває.\n+Розбиває бочки, ящики, глечики та меблі у вашому радіусі й підбирає те, що випало, якщо це дозволяють список і ліміти.\nНа базах і поруч із ними нічого не чіпає, навіть на покинутих. Не чіпає й те, на чому стоїть скриня чи інший предмет, який можна використати.",
     "-Hiçbir şeyi kırmaz.\n+Yarıçapındaki fıçıları, kasaları, küpleri ve mobilyaları kırar, listen ve limitlerin izin veriyorsa düşenleri toplar.\nÜslerin içinde ve yakınında hiçbir şeye dokunmaz, terk edilmiş olsalar bile. Üzerinde sandık ya da kullanılabilir başka bir şey duranları da kırmaz.",
     "-何も壊しません。\n+範囲内の樽、木箱、壺、家具を壊し、リストと上限に合うものが落ちたら拾います。\n拠点の中とそのすぐ近くでは、放棄された拠点でも何も壊しません。宝箱や使えるものが載っているものも壊しません。",
     "-아무것도 부수지 않습니다.\n+범위 안의 통, 나무 궤짝, 항아리, 가구를 부수고 목록과 한도에 맞는 것이 떨어지면 줍습니다.\n기지 안과 바로 근처에서는 버려진 기지라도 아무것도 부수지 않습니다. 위에 상자나 사용할 수 있는 물건이 놓인 것도 부수지 않습니다.",
     "-不会砸碎任何东西。\n+砸碎你范围内的木桶、板条箱、罐子和家具，并拾取掉出来的、清单和上限允许的物品。\n基地内和基地旁的东西一律不碰，废弃的基地也一样。上面放着宝箱或其他可使用物品的也不会砸。",
     "-不會砸碎任何東西。\n+砸碎你範圍內的木桶、板條箱、罐子和家具，並拾取掉出來的、清單和上限允許的物品。\n基地內和基地旁的東西一律不碰，廢棄的基地也一樣。上面放著寶箱或其他可使用物品的也不會砸。",
     "-ไม่ทุบอะไรเลย\n+ทุบถัง ลังไม้ ไห และเฟอร์นิเจอร์\u200bในรัศมีของคุณ\u200bแล้วเก็บของที่ตกลงมา\u200bหากรายการ\u200bและขีดจำกัดของคุณอนุญาต\nจะไม่แตะต้องสิ่งใด\u200bในฐานหรือใกล้ฐาน\u200bแม้เป็นฐานร้าง สิ่งที่มีหีบ\u200bหรือของที่ใช้ได้วางอยู่ข้างบน\u200bก็จะไม่ถูกทุบ"},
    // HelpFinds
    {"-Quest objects, collectibles and one-of-a-kind finds are left for you, also in chests.\n+Harvestables and World Chests take them too.\nSome quests are only offered while you haven't found their object yet, so taking it early can cost you the quest.",
     "-Questobjekte, Sammlerstücke und einmalige Funde bleiben dir überlassen, auch in Truhen.\n+Erntbares und Truhen in der Welt nehmen auch sie mit.\nManche Quests werden nur angeboten, solange du ihr Objekt noch nicht gefunden hast. Zu früh genommen, kann dir die Quest entgehen.",
     "-Les objets de quête, les objets de collection et les trouvailles uniques vous sont laissés, même dans les coffres.\n+Les récoltes et les coffres du monde les prennent aussi.\nCertaines quêtes ne sont proposées que tant que vous n'avez pas trouvé leur objet : le prendre trop tôt peut vous en priver.",
     "-Oggetti di missione, collezionabili e ritrovamenti unici restano a te, anche nei forzieri.\n+Li prende anche da raccolti e forzieri nel mondo.\nAlcune missioni vengono offerte solo finché non hai trovato il loro oggetto: prenderlo troppo presto può fartele perdere.",
     "-Te deja los objetos de misión, los coleccionables y los hallazgos únicos, también en cofres.\n+Los toma también, de los cosechables y los cofres del mundo.\nAlgunas misiones solo se ofrecen mientras no hayas encontrado su objeto, así que tomarlo antes de tiempo puede costarte la misión.",
     "-Itens de missão, colecionáveis e achados únicos ficam para você, também em baús.\n+Pega-os também, das colheitas e dos baús do mundo.\nAlgumas missões só são oferecidas enquanto você não encontrou o objeto delas. Pegá-lo cedo demais pode custar a missão.",
     "-Przedmioty z zadań, kolekcjonerskie i jedyne w swoim rodzaju zostają dla ciebie, także w skrzyniach.\n+Zabiera także je, ze zbiorów i skrzyń w świecie.\nNiektóre zadania są dostępne tylko, dopóki nie znajdziesz ich przedmiotu, więc zabranie go za wcześnie może cię pozbawić zadania.",
     "-Предметы для заданий, предметы коллекций и уникальные находки остаются вам, в том числе в сундуках.\n+Берёт и их, из растений и сундуков в мире.\nНекоторые задания предлагают, только пока вы не нашли их предмет: взяв его слишком рано, можно лишиться задания.",
     "-Предмети для завдань, предмети колекцій та унікальні знахідки лишаються вам, зокрема в скринях.\n+Бере і їх, з рослин і скринь у світі.\nДеякі завдання пропонують, лише доки ви не знайшли їхній предмет: узявши його зарано, можна втратити завдання.",
     "-Görev nesneleri, koleksiyonluk eşyalar ve eşi olmayan buluntular sana bırakılır, sandıklardakiler de.\n+Hasattan ve dünyadaki sandıklardan bunları da alır.\nBazı görevler yalnızca nesnelerini henüz bulmadıysan sunulur. Erken almak görevi kaçırmana yol açabilir.",
     "-クエストの品、コレクティブル、一つしかない品は、宝箱の中のものも含めて残しておきます。\n+収穫物とワールドの宝箱から、それらも回収します。\n目当ての品をまだ見つけていない間しか受けられないクエストがあり、先に取ると受けられなくなることがあります。",
     "-퀘스트 물건, 수집품, 하나뿐인 물건은 상자 안에 있어도 남겨 둡니다.\n+수확물과 월드의 상자에서 이런 것도 가져옵니다.\n일부 퀘스트는 해당 물건을 아직 찾지 못한 동안에만 받을 수 있어, 너무 일찍 가져오면 퀘스트를 놓칠 수 있습니다.",
     "-任务物品、收集品和独一无二的物品会留给你自己，宝箱里的也一样。\n+采集和开启世界宝箱时，也会拿取它们。\n有些任务只在你尚未找到相应物品时才会出现，过早拿走可能会错过任务。",
     "-任務物品、收集品和獨一無二的物品會留給你自己，寶箱裡的也一樣。\n+採集和開啟世界寶箱時，也會拿取它們。\n有些任務只在你尚未找到相應物品時才會出現，過早拿走可能會錯過任務。",
     "-ของในภารกิจ ของสะสม \u200bและของที่มีชิ้นเดียว\u200bจะเหลือไว้ให้คุณ รวมถึงในหีบ\n+เก็บของเหล่านี้\u200bจากพืชและหีบในโลกด้วย\nภารกิจบางอย่าง\u200bจะเสนอให้ก็ต่อเมื่อ\u200bคุณยังไม่พบของชิ้นนั้น \u200bการเก็บเร็วเกินไป\u200bอาจทำให้พลาดภารกิจ"},
    // HelpSalvage
    {"-Keeps the gear it picks up.\n+Turns gear it has picked up into runes, if its rarity and its level are not above the two below.\n~Also salvages all other gear in your backpack, even what you crafted or picked up yourself. Not what you wear, what is in your action bar, what you marked in Quick Deposit, tools, or what your item list skips.\nSalvaged gear is gone for good.\nOne-of-a-kind finds are never salvaged.",
     "-Aufgehobene Ausrüstung bleibt, wie sie ist.\n+Macht aufgehobene Ausrüstung zu Runen, wenn Seltenheit und Stufe die beiden Werte darunter nicht übersteigen.\n~Zerlegt auch alle andere Ausrüstung in deinem Rucksack, selbst Hergestelltes und Aufgehobenes. Nicht aber Getragenes, die Aktionsleiste, in Quick Deposit Markiertes, Werkzeuge und was deine Liste auslässt.\nZerlegtes ist endgültig weg.\nEinmalige Funde werden nie zerlegt.",
     "-L'équipement ramassé est gardé tel quel.\n+Transforme en runes l'équipement ramassé, si sa rareté et son niveau ne dépassent pas les deux valeurs ci-dessous.\n~Démantèle aussi tout autre équipement de votre sac, même fabriqué ou ramassé par vous. Sauf ce que vous portez, ce qui est dans votre barre d'actions, ce que vous avez marqué dans Quick Deposit, les outils et ce que votre liste exclut.\nL'équipement démantelé est perdu pour de bon.\nLes trouvailles uniques ne sont jamais démantelées.",
     "-L'equipaggiamento raccolto resta com'è.\n+Trasforma in rune l'equipaggiamento raccolto, se rarità e livello non superano i due valori qui sotto.\n~Ricicla anche tutto l'altro equipaggiamento nello zaino, pure se creato o raccolto da te. Non ciò che indossi, ciò che è nella barra delle azioni, ciò che hai segnato in Quick Deposit, gli attrezzi e ciò che la tua lista esclude.\nCiò che viene riciclato è perso per sempre.\nI ritrovamenti unici non vengono mai riciclati.",
     "-El equipo recogido se queda como está.\n+Convierte en runas el equipo recogido, si su rareza y su nivel no superan los dos valores de abajo.\n~Recicla también el resto del equipo de tu mochila, incluso lo que fabricaste o recogiste tú. No lo que llevas puesto, lo que está en tu barra de acción, lo que marcaste en Quick Deposit, las herramientas ni lo que tu lista excluye.\nEl equipo reciclado se pierde para siempre.\nLos hallazgos únicos nunca se reciclan.",
     "-O equipamento recolhido fica como está.\n+Transforma em runas o equipamento recolhido, se a raridade e o nível não passarem dos dois valores abaixo.\n~Recicla também o resto do equipamento na sua mochila, até o que você fabricou ou pegou. Não o que você veste, o que está na barra de ação, o que você marcou no Quick Deposit, ferramentas nem o que sua lista exclui.\nO que for reciclado se perde para sempre.\nAchados únicos nunca são reciclados.",
     "-Zebrany ekwipunek pozostaje bez zmian.\n+Zamienia zebrany ekwipunek w runy, jeśli rzadkość i poziom nie przekraczają dwóch wartości poniżej.\n~Rozmontowuje też cały inny ekwipunek w twoim plecaku, nawet wytworzony lub podniesiony przez ciebie. Nie rusza tego, co nosisz, co jest na pasku akcji, co zaznaczono w Quick Deposit, narzędzi ani tego, co pomija twoja lista.\nRozmontowany ekwipunek przepada na zawsze.\nPrzedmioty jedyne w swoim rodzaju nigdy nie są rozmontowywane.",
     "-Подобранное снаряжение остаётся как есть.\n+Превращает подобранное снаряжение в руны, если его редкость и уровень не выше двух значений ниже.\n~Разбирает и всё остальное снаряжение в вашем рюкзаке, даже созданное или поднятое вами. Кроме того, что на вас надето, что лежит на панели действий, что отмечено в Quick Deposit, инструментов и того, что исключает ваш список.\nРазобранное не вернуть.\nУникальные находки никогда не разбираются.",
     "-Підібране спорядження лишається як є.\n+Перетворює підібране спорядження на руни, якщо його рідкість і рівень не вищі за два значення нижче.\n~Розбирає й усе інше спорядження у вашому рюкзаку, навіть створене чи підняте вами. Крім того, що на вас надіто, що лежить на панелі дій, що позначено в Quick Deposit, інструментів і того, що виключає ваш список.\nРозібране не повернути.\nУнікальні знахідки ніколи не розбираються.",
     "-Toplanan ekipman olduğu gibi kalır.\n+Toplanan ekipmanı, nadirliği ve seviyesi aşağıdaki iki değeri aşmıyorsa rünlere çevirir.\n~Sırt çantandaki diğer tüm ekipmanı da parçalar, kendi ürettiklerin ve topladıkların dahil. Giydiklerine, eylem çubuğundakilere, Quick Deposit'te işaretlediklerine, aletlere ve listenin hariç tuttuklarına dokunmaz.\nParçalanan ekipman geri gelmez.\nEşi olmayan buluntular asla parçalanmaz.",
     "-拾った装備はそのまま残します。\n+拾った装備のうち、レア度とレベルが下の2つの値以下のものをルーンに変えます。\n~自分で作った物や拾った物も含め、バックパック内のほかの装備も回収します。身に着けている物、アクションバーの物、Quick Depositで印を付けた物、ツール、リストで除外した物は回収しません。\n回収した装備は元に戻せません。\n一つしかない品は決して回収しません。",
     "-주운 장비를 그대로 둡니다.\n+주운 장비의 희귀도와 레벨이 아래 두 값을 넘지 않으면 룬으로 바꿉니다.\n~직접 만들거나 주운 것을 포함해 배낭 안의 다른 장비도 분해합니다. 착용 중인 것, 액션 바에 있는 것, Quick Deposit에서 표시한 것, 도구, 목록에서 제외한 것은 분해하지 않습니다.\n분해한 장비는 되돌릴 수 없습니다.\n하나뿐인 물건은 절대 분해하지 않습니다.",
     "-拾取到的装备保持原样。\n+把拾取到的、稀有度和等级都不超过下面两项的装备变成符文。\n~背包里的其他装备也会拆解，包括你自己制作或拾取的。你穿戴的、动作栏里的、在 Quick Deposit 里标记的、工具，以及你的列表排除的不会拆解。\n拆解后的装备无法恢复。\n独一无二的物品绝不会被拆解。",
     "-拾取到的裝備保持原樣。\n+把拾取到的、稀有度和等級都不超過下面兩項的裝備變成符文。\n~背包裡的其他裝備也會拆解，包括你自己製作或拾取的。你穿戴的、動作欄裡的、在 Quick Deposit 裡標記的、工具，以及你的清單排除的不會拆解。\n拆解後的裝備無法恢復。\n獨一無二的物品絕不會被拆解。",
     "-อุปกรณ์ที่เก็บได้จะคงอยู่ตามเดิม\n+เปลี่ยนอุปกรณ์ที่เก็บได้เป็นรูน หากความหายากและเลเวล\u200bไม่เกินสองค่าด้านล่าง\n~ย่อยอุปกรณ์อื่นทั้งหมด\u200bในกระเป๋าด้วย \u200bแม้แต่ที่คุณสร้าง\u200bหรือเก็บเอง \u200bยกเว้นสิ่งที่คุณสวมใส่ \u200bสิ่งที่อยู่ในแถบคำสั่ง \u200bสิ่งที่คุณทำเครื่องหมายไว้\u200bใน Quick Deposit \u200bเครื่องมือ \u200bและสิ่งที่รายการของคุณยกเว้น\nอุปกรณ์ที่ย่อยแล้วจะหายไปถาวร\nของที่มีชิ้นเดียว\u200bจะไม่ถูกย่อย"},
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
    {"The highest level of gear it may salvage. Anything above it is kept.\n=Gear of every level may be salvaged.",
     "Die höchste Stufe, die zerlegt werden darf. Alles darüber bleibt.\n=Ausrüstung jeder Stufe darf zerlegt werden.",
     "Le niveau d'équipement maximal qu'il peut démanteler. Tout ce qui est au-dessus est gardé.\n=L'équipement de tout niveau peut être démantelé.",
     "Il livello massimo dell'equipaggiamento che può riciclare. Tutto ciò che è superiore resta.\n=Può riciclare equipaggiamento di ogni livello.",
     "El nivel máximo del equipo que puede reciclar. Todo lo que esté por encima se conserva.\n=Puede reciclar equipo de cualquier nivel.",
     "O nível máximo do equipamento que pode ser reciclado. Tudo acima disso é mantido.\n=Equipamento de qualquer nível pode ser reciclado.",
     "Najwyższy poziom ekwipunku, który wolno rozmontować. Wszystko powyżej zostaje.\n=Wolno rozmontować ekwipunek każdego poziomu.",
     "Наивысший уровень снаряжения, которое можно разбирать. Всё выше остаётся.\n=Можно разбирать снаряжение любого уровня.",
     "Найвищий рівень спорядження, яке можна розбирати. Усе вище лишається.\n=Можна розбирати спорядження будь-якого рівня.",
     "Parçalanabilecek en yüksek ekipman seviyesi. Üzerindeki her şey saklanır.\n=Her seviyeden ekipman parçalanabilir.",
     "回収してよい装備の最高レベルです。それを超えるものは残します。\n=どのレベルの装備も回収の対象になります。",
     "분해해도 되는 장비의 최고 레벨입니다. 그보다 높은 것은 남겨 둡니다.\n=모든 레벨의 장비를 분해할 수 있습니다.",
     "允许拆解的最高装备等级。高于它的都会保留。\n=任何等级的装备都可以拆解。",
     "允許拆解的最高裝備等級。高於它的都會保留。\n=任何等級的裝備都可以拆解。",
     "เลเวลอุปกรณ์สูงสุดที่ย่อยได้ สิ่งที่สูงกว่านั้นจะถูกเก็บไว้\n=ย่อยอุปกรณ์ได้ทุกเลเวล"},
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
    // HelpTaming
    {"~Goes on while you tame animals, and picks up thrown bait too.\nWith On, auto loot rests while you tame: from taking bait in hand until the animal is tamed or you walk away.",
     "~Macht auch beim Zähmen weiter und hebt auch geworfenes Köderfutter auf.\nBei An ruht Auto-Loot beim Zähmen: ab dem Köderfutter in der Hand, bis das Tier gezähmt ist oder du weggehst.",
     "~Continue pendant le domptage, et ramasse aussi les appâts lancés.\nAvec Activé, le butin automatique se met en pause pendant le domptage : dès que vous tenez un appât, jusqu'à ce que l'animal soit dompté ou que vous vous éloigniez.",
     "~Continua anche mentre domi un animale, e raccoglie anche le esche lanciate.\nCon Sì, il bottino automatico si ferma mentre domi: da quando prendi in mano un'esca finché l'animale è domato o ti allontani.",
     "~Sigue aunque estés domando, y recoge también los cebos lanzados.\nCon Sí, el botín automático se detiene mientras domas: desde que llevas un cebo en la mano hasta que el animal está domado o te alejas.",
     "~Continua mesmo enquanto você doma, e pega também as iscas lançadas.\nCom Ligado, o saque automático pausa enquanto você doma: desde a isca na mão até o animal ser domado ou você se afastar.",
     "~Działa także podczas oswajania i zbiera również rzucone przynęty.\nPrzy ustawieniu Wł. auto-zbieranie wstrzymuje się podczas oswajania: od wzięcia przynęty do ręki, aż oswoisz zwierzę lub odejdziesz.",
     "~Работает и во время приручения, и подбирает брошенные приманки.\nПри значении Вкл. автосбор ждёт, пока вы приручаете: с приманки в руке и до тех пор, пока животное не приручено или вы не отошли.",
     "~Працює й під час приручення та підбирає кинуті приманки.\nЗа значення Увімк. автозбирання чекає, поки ви приручаєте: від приманки в руці, доки тварину не приручено або ви не відійшли.",
     "~Evcilleştirirken de çalışır ve atılan yemleri de toplar.\nAçık seçiliyken otomatik toplama evcilleştirme boyunca bekler: yemi eline almandan hayvan evcilleşene ya da sen uzaklaşana kadar.",
     "~飼いならしている間も回収を続け、投げた餌も拾います。\nオンでは、飼いならしている間は自動回収を休みます。捕獲用餌を手に持ってから、動物が懐くか、その場を離れるまでです。",
     "~길들이는 동안에도 계속 줍고, 던진 미끼도 줍습니다.\n켜기로 두면 길들이는 동안 자동 획득을 쉽니다. 먹이 미끼를 손에 든 때부터 동물이 길들거나 그 자리를 떠날 때까지입니다.",
     "~驯服动物时也继续拾取，扔出的诱饵也会捡起。\n设为“开”时，驯服期间自动拾取会暂停：从手持诱饵开始，直到动物被驯服或你离开。",
     "~馴服動物時也繼續拾取，丟出的誘餌也會撿起。\n設為「開」時，馴服期間自動拾取會暫停：從手持誘餌開始，直到動物被馴服或你離開。",
     "~ทำงานต่อแม้คุณกำลัง\u200bฝึกสัตว์ \u200bและเก็บอาหารล่อที่โยนไปด้วย\nเมื่อเลือกเปิด \u200bการเก็บอัตโนมัติ\u200bจะหยุดพักขณะคุณฝึกสัตว์: \u200bตั้งแต่ถืออาหารล่อ\u200bจนสัตว์เชื่อง\u200bหรือคุณเดินจากไป"},
    // HelpSight
    {"*As with On, but only chests your character can see, none behind a wall.",
     "*Wie An, aber nur für Truhen in Sicht, keine hinter Wänden.",
     "*Comme Activé, mais seulement les coffres en vue.",
     "*Come Sì, ma solo i forzieri che il tuo personaggio può vedere, non dietro un muro.",
     "*Como Sí, pero solo los cofres que tu personaje puede ver, no tras un muro.",
     "*Como Ligado, mas só os baús que seu personagem consegue ver, não atrás de paredes.",
     "*Jak Wł., ale tylko skrzynie w zasięgu wzroku, nie za ścianą.",
     "*Как Вкл., но только видимые сундуки, не за стеной.",
     "*Як Увімк., але лише видимі скрині, не за стіною.",
     "*Açık gibi, ama yalnızca karakterinin görebildiği sandıklar, duvar arkasındakiler değil.",
     "*オンと同じですが、キャラクターから見える宝箱だけを開け、壁の向こうの宝箱は開けません。",
     "*켜기와 같지만 캐릭터에게 보이는 상자만 엽니다. 벽 뒤의 상자는 열지 않습니다.",
     "*与“开”相同，但只打开你的角色能看到的宝箱，不开墙后的。",
     "*與「開」相同，但只打開你的角色能看到的寶箱，不開牆後的。",
     "*เหมือนเปิด \u200bแต่เฉพาะหีบ\u200bที่ตัวละครของคุณ\u200bมองเห็น \u200bไม่รวมหีบหลังกำแพง"},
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
    {"Your list: not autolooted", "Deine Liste: bleibt liegen", "Votre liste : non ramassés", "La tua lista: non raccolti", "Tu lista: no se recoge", "Sua lista: não pegar", "Twoja lista: niezbierane", "Ваш список: не подбирается", "Ваш список: не підбирається", "Listen: toplanmaz", "リスト：拾わない", "내 목록: 줍지 않음", "你的列表：不拾取", "你的清單：不拾取", "รายการของคุณ: ไม่เก็บ"},
    // ListTake
    {"Your list: autolooted", "Deine Liste: wird aufgehoben", "Votre liste : ramassés", "La tua lista: raccolti", "Tu lista: se recoge", "Sua lista: pegar", "Twoja lista: zbierane", "Ваш список: подбирается", "Ваш список: підбирається", "Listen: toplanır", "リスト：拾う", "내 목록: 주움", "你的列表：拾取", "你的清單：拾取", "รายการของคุณ: เก็บ"},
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
    {"At the limit: not autolooted", "Am Limit: bleibt liegen", "Limite atteinte : non ramassés", "Al limite: non raccolti", "En el límite: no se recoge", "No limite: não pegar", "Limit osiągnięty: niezbierane", "Лимит достигнут: не подбирается", "Ліміт досягнуто: не підбирається", "Limitte: toplanmaz", "上限に到達：拾わない", "한도 도달: 줍지 않음", "已达上限：不拾取", "已達上限：不拾取", "ถึงขีดจำกัดแล้ว: ไม่เก็บ"},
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
    // TellRow
    {"Message when a limit is reached",
     "Meldung, wenn ein Limit erreicht ist",
     "Message quand une limite est atteinte",
     "Messaggio quando si raggiunge un limite",
     "Aviso al alcanzar un límite",
     "Aviso ao atingir um limite",
     "Komunikat o osiągnięciu limitu",
     "Сообщение о достижении лимита",
     "Повідомлення про досягнення ліміту",
     "Bir sınıra ulaşıldığında mesaj",
     "上限に達したときのメッセージ",
     "한도에 도달했을 때 메시지",
     "达到上限时的提示",
     "達到上限時的提示",
     "ข้อความเมื่อถึงขีดจำกัด"},
    // TellAlways
    {"Every 10 Minutes", "Alle 10 Minuten", "Toutes les 10 minutes", "Ogni 10 minuti", "Cada 10 minutos", "A cada 10 minutos", "Co 10 minut", "Каждые 10 минут", "Кожні 10 хвилин", "10 dakikada bir", "10分ごと", "10분마다", "每 10 分钟", "每 10 分鐘", "ทุก 10 นาที"},
    // TellSession
    {"Once per Session", "Einmal pro Sitzung", "Une fois par session", "Una volta per sessione", "Una vez por sesión", "Uma vez por sessão", "Raz na sesję", "Один раз за сеанс", "Один раз за сеанс", "Oturumda bir kez", "プレイごとに1回", "접속할 때마다 한 번", "每次游戏一次", "每次遊戲一次", "ครั้งเดียวต่อการเล่นหนึ่งรอบ"},
    // TellOnce
    {"Only Once", "Nur einmal", "Une seule fois", "Una volta sola", "Solo una vez", "Só uma vez", "Tylko raz", "Только один раз", "Лише один раз", "Yalnızca bir kez", "1回だけ", "한 번만", "仅一次", "僅一次", "ครั้งเดียว"},
    // Never
    {"Never", "Nie", "Jamais", "Mai", "Nunca", "Nunca", "Nigdy", "Никогда", "Ніколи", "Hiçbir zaman", "表示しない", "표시 안 함", "从不", "從不", "ไม่ต้องแจ้ง"},
    // TellAgain
    {"An item is announced again once you are a tenth below its limit.",
     "Ein Gegenstand wird erst wieder gemeldet, wenn du ein Zehntel unter seinem Limit bist.",
     "Un objet est signalé de nouveau dès que vous êtes un dixième sous sa limite.",
     "Un oggetto viene segnalato di nuovo quando sei un decimo sotto il suo limite.",
     "Un objeto se vuelve a avisar cuando estás un décimo por debajo de su límite.",
     "Um item é avisado de novo quando você fica um décimo abaixo do limite dele.",
     "Komunikat o przedmiocie wróci, gdy będziesz mieć o jedną dziesiątą mniej niż limit.",
     "О предмете сообщат снова, когда его станет на десятую часть меньше лимита.",
     "Про предмет скажуть знову, коли його стане на десяту частину менше.",
     "Bir eşya, sınırının onda biri kadar altına indiğinde yeniden bildirilir.",
     "所持数が上限より1割減ると、そのアイテムを再び知らせます。",
     "보유량이 한도보다 10% 줄면 그 아이템을 다시 알립니다.",
     "数量比上限少一成后，会再次提示该物品。",
     "數量比上限少一成後，會再次提示該物品。",
     "จะแจ้งไอเท็มนั้นอีกครั้งเมื่อมีน้อยกว่าขีดจำกัดราวหนึ่งในสิบ"},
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
    // HintLeave
    {"Don't Auto Loot",
     "Kein Auto-Loot",
     "Ne pas ramasser automatiquement",
     "Non raccogliere in automatico",
     "No recoger automáticamente",
     "Não coletar automaticamente",
     "Nie zbieraj automatycznie",
     "Не собирать автоматически",
     "Не збирати автоматично",
     "Otomatik toplanmasın",
     "自動回収しない",
     "자동 획득 안 함",
     "不自动拾取",
     "不自動拾取",
     "ไม่เก็บอัตโนมัติ"},
    // HintTake
    {"Allow Auto Loot",
     "Auto-Loot erlauben",
     "Ramasser automatiquement",
     "Raccogli in automatico",
     "Recoger automáticamente",
     "Coletar automaticamente",
     "Zbieraj automatycznie",
     "Собирать автоматически",
     "Збирати автоматично",
     "Otomatik toplansın",
     "自動回収する",
     "자동 획득하기",
     "自动拾取",
     "自動拾取",
     "เก็บอัตโนมัติ"},
    // Salvaged
    {"Salvaged", "Zerlegt", "Démantelé", "Riciclato", "Reciclado", "Reciclado", "Rozmontowano", "Разобрано", "Розібрано", "Parçalandı", "回収しました", "분해함", "已拆解", "已拆解", "ย่อยแล้ว"},
    // LevelIs
    {"Level %d", "Stufe %d", "Niveau %d", "Livello %d", "Nivel %d", "Nível %d", "Poziom %d", "Уровень %d", "Рівень %d", "Seviye %d", "レベル %d", "레벨 %d", "等级 %d", "等級 %d", "เลเวล %d"},
    // NotPicked
    {"Not autolooted", "Nicht automatisch aufgehoben", "Non ramassé automatiquement", "Non raccolto automaticamente", "No recogido automáticamente", "Não coletado automaticamente", "Nie zebrano automatycznie", "Не подобрано автоматически", "Не підібрано автоматично", "Otomatik toplanmadı", "自動回収されませんでした", "자동 획득 안 됨", "未自动拾取", "未自動拾取", "ไม่ได้เก็บอัตโนมัติ"},
    // ChestUnique
    {"Chest with a one-of-a-kind find", "Truhe mit einmaligem Fund", "Coffre : pièce unique", "Forziere: pezzo unico", "Cofre con hallazgo único",
     "Baú: achado único", "Skrzynia z unikatem", "Уникальная вещь", "Унікальна річ", "Eşi olmayan buluntu",
     "一つしかない品が入った宝箱", "하나뿐인 물건이 든 상자", "宝箱里有独一无二的物品", "寶箱裡有獨一無二的物品", "หีบที่มีของชิ้นเดียว"},
    // ChestQuest
    {"Chest with a quest item", "Truhe mit Questgegenstand", "Coffre de quête", "Forziere di missione", "Cofre de misión",
     "Baú de missão", "Skrzynia z zadania", "Сундук задания", "Скриня завдання", "Görev sandığı",
     "クエスト品が入った宝箱", "퀘스트 물건이 든 상자", "宝箱里有任务物品", "寶箱裡有任務物品", "หีบที่มีของภารกิจ"},
    // WhySetTo (one of the settings and what it is at)
    {"\"%s\" is set to \"%s\" in your Auto Loot settings.",
     "\"%s\" steht in deinen Auto-Loot-Einstellungen auf \"%s\".",
     "\"%s\" est réglé sur \"%s\" dans vos réglages du butin automatique.",
     "\"%s\" è impostato su \"%s\" nelle impostazioni del bottino automatico.",
     "\"%s\" está en \"%s\" en tus ajustes de botín automático.",
     "\"%s\" está em \"%s\" nas suas opções de saque automático.",
     "Twoje ustawienie \"%s\" to \"%s\".",
     "В ваших настройках автосбора \"%s\": \"%s\".",
     "У ваших налаштуваннях автозбирання \"%s\": \"%s\".",
     "Otomatik toplama ayarlarında \"%s\": \"%s\".",
     "自動回収の設定で「%s」が「%s」になっています。",
     "자동 획득 설정의 \"%s\" 항목이 \"%s\" 상태입니다.",
     "你的自动拾取设置中“%s”为“%s”。",
     "你的自動拾取設定中「%s」為「%s」。",
     "ในการตั้งค่า\u200bเก็บอัตโนมัติ\u200bของคุณ \"%s\" เป็น \"%s\""},
    // WhyVisitor
    {"You are a visitor in this world, so nothing is picked up for you.",
     "Du bist in dieser Welt Besucher, darum wird für dich nichts aufgehoben.",
     "Vous êtes visiteur dans ce monde : rien n'est ramassé pour vous.",
     "Sei un visitatore in questo mondo: per te non viene raccolto nulla.",
     "Eres visitante en este mundo, así que no se recoge nada para ti.",
     "Você é visitante neste mundo, então nada é coletado para você.",
     "Jesteś gościem w tym świecie, więc nic nie jest dla ciebie zbierane.",
     "Вы гость в этом мире, поэтому для вас ничего не подбирается.",
     "Ви гість у цьому світі, тому для вас нічого не підбирається.",
     "Bu dünyada ziyaretçisin, bu yüzden senin için hiçbir şey toplanmaz.",
     "この世界では訪問者なので、自動では何も拾いません。",
     "이 세계에서는 방문자이므로 아무것도 자동으로 줍지 않습니다.",
     "你在这个世界是访客，因此不会为你拾取任何东西。",
     "你在這個世界是訪客，因此不會為你拾取任何東西。",
     "คุณเป็นผู้มาเยือน\u200bในโลกนี้ จึงไม่มีการเก็บของ\u200bให้คุณ"},
    // WhyOther
    {"Auto Loot only empties corpses and world chests.",
     "Auto-Loot leert nur Leichen und Truhen in der Welt.",
     "Le butin automatique ne vide que les cadavres et les coffres du monde.",
     "Il bottino automatico svuota solo cadaveri e forzieri nel mondo.",
     "El botín automático solo vacía cadáveres y cofres del mundo.",
     "O saque automático só esvazia cadáveres e baús do mundo.",
     "Automatyczne zbieranie opróżnia tylko zwłoki i skrzynie w świecie.",
     "Автосбор опустошает только трупы и сундуки в мире.",
     "Автозбирання спорожнює лише трупи та скрині у світі.",
     "Otomatik toplama yalnızca cesetleri ve dünyadaki sandıkları boşaltır.",
     "自動回収が空にするのは、死体とワールドの宝箱だけです。",
     "자동 획득은 시체와 월드 상자만 비웁니다.",
     "自动拾取只会清空尸体和世界宝箱。",
     "自動拾取只會清空屍體和世界寶箱。",
     "เก็บอัตโนมัติ\u200bจะเก็บของจากซากศพ\u200bและหีบในโลกเท่านั้น"},
    // WhySkipped
    {"It is on your list of items to skip.",
     "Der Gegenstand steht auf deiner Liste und bleibt liegen.",
     "Cet objet est sur votre liste de ce qui n'est pas ramassé.",
     "È nella tua lista di ciò che non va raccolto.",
     "Está en tu lista de lo que no se recoge.",
     "Está na sua lista do que não pegar.",
     "Jest na twojej liście rzeczy niezbieranych.",
     "Предмет в вашем списке того, что не подбирается.",
     "Предмет у вашому списку того, що не підбирається.",
     "Toplanmayacaklar listende.",
     "拾わないもののリストに入っています。",
     "줍지 않을 목록에 있습니다.",
     "它在你的不拾取列表中。",
     "它在你的不拾取清單中。",
     "อยู่ในรายการ\u200bที่คุณไม่ให้เก็บ"},
    // WhyCategory (%s the category)
    {"Its category, %s, is on your list of what to skip.",
     "Die Kategorie %s steht auf deiner Liste und bleibt liegen.",
     "Sa catégorie, %s, est sur votre liste de ce qui n'est pas ramassé.",
     "La sua categoria, %s, è nella tua lista di ciò che non va raccolto.",
     "Su categoría, %s, está en tu lista de lo que no se recoge.",
     "A categoria %s está na sua lista do que não pegar.",
     "Kategoria %s jest na twojej liście rzeczy niezbieranych.",
     "Его категория (%s) в вашем списке того, что не подбирается.",
     "Його категорія (%s) у вашому списку того, що не підбирається.",
     "Kategorisi (%s) toplanmayacaklar listende.",
     "カテゴリ「%s」が拾わないもののリストに入っています。",
     "분류(%s)가 줍지 않을 목록에 있습니다.",
     "它的类别（%s）在你的不拾取列表中。",
     "它的類別（%s）在你的不拾取清單中。",
     "หมวดหมู่ (%s) อยู่ในรายการ\u200bที่คุณไม่ให้เก็บ"},
    // WhyNotListed
    {"You only pick up what is on your list, and this isn't on it.",
     "Du hebst nur auf, was auf deiner Liste steht, und das hier steht nicht darauf.",
     "Vous ne ramassez que ce qui est sur votre liste, et ceci n'y est pas.",
     "Raccogli solo ciò che è nella tua lista, e questo non c'è.",
     "Solo recoges lo que está en tu lista, y esto no está.",
     "Você só pega o que está na sua lista, e isto não está nela.",
     "Zbierasz tylko to, co jest na twojej liście, a tego na niej nie ma.",
     "Подбирается только то, что есть в вашем списке, а этого в нём нет.",
     "Підбирається лише те, що є у вашому списку, а цього в ньому немає.",
     "Yalnızca listendekiler toplanır ve bu listende yok.",
     "リストにあるものだけを拾う設定で、これはリストにありません。",
     "목록에 있는 것만 줍도록 되어 있고, 이것은 목록에 없습니다.",
     "你只拾取列表中的物品，而它不在列表中。",
     "你只拾取清單中的物品，而它不在清單中。",
     "คุณเก็บเฉพาะของ\u200bในรายการของคุณ และสิ่งนี้\u200bไม่ได้อยู่ในรายการ"},
    // WhyLimit (how many the player has, and their limit)
    {"You have %s in your backpack and bases. Your limit is %s.",
     "Du hast %s in Rucksack und Basen. Dein Limit ist %s.",
     "Vous en avez %s dans votre sac et vos bases. Votre limite est de %s.",
     "Ne hai %s nello zaino e nelle basi. Il tuo limite è %s.",
     "Tienes %s en tu mochila y tus bases. Tu límite es %s.",
     "Você tem %s na mochila e nas bases. Seu limite é %s.",
     "Masz %s w plecaku i bazach. Twój limit to %s.",
     "У вас %s в рюкзаке и на базах. Ваш лимит: %s.",
     "У вас %s у рюкзаку та на базах. Ваш ліміт: %s.",
     "Sırt çantanda ve üslerinde %s tane var. Sınırın %s.",
     "バックパックと拠点に合わせて%s個あり、上限は%s個です。",
     "배낭과 기지에 %s개가 있고, 한도는 %s개입니다.",
     "你的背包和基地里共有 %s 个，上限为 %s 个。",
     "你的背包和基地裡共有 %s 個，上限為 %s 個。",
     "คุณมี %s ชิ้น\u200bในกระเป๋าและฐาน ขีดจำกัด\u200bของคุณคือ %s"},
    // WhyGear (the piece's level, and the lowest that is picked up)
    {"Its level, %s, is below your lowest gear level, %s.",
     "Stufe %s liegt unter deiner niedrigsten Ausrüstungsstufe (%s).",
     "Son niveau (%s) est inférieur à votre niveau d'équipement minimal (%s).",
     "Il suo livello (%s) è sotto il tuo livello minimo dell'equipaggiamento (%s).",
     "Su nivel (%s) es menor que tu nivel mínimo del equipo (%s).",
     "O nível %s está abaixo do seu nível mínimo do equipamento (%s).",
     "Poziom %s jest niższy niż twój najniższy poziom ekwipunku (%s).",
     "Уровень %s ниже вашего мин. уровня снаряжения (%s).",
     "Рівень %s нижчий за ваш мін. рівень спорядження (%s).",
     "Seviyesi (%s), en düşük ekipman seviyenin (%s) altında.",
     "レベル%sは、装備の最低レベル（%s）より低いです。",
     "레벨 %s은(는) 장비 최저 레벨(%s)보다 낮습니다.",
     "等级 %s 低于你的装备最低等级（%s）。",
     "等級 %s 低於你的裝備最低等級（%s）。",
     "เลเวล %s ต่ำกว่า\u200bเลเวลอุปกรณ์ต่ำสุด\u200bของคุณ (%s)"},
    // WhyRadius (%s in meters)
    {"It is farther away than your radius, %s m.",
     "Es liegt weiter weg als dein Radius (%s m).",
     "C'est plus loin que votre rayon (%s m).",
     "È più lontano del tuo raggio (%s m).",
     "Está más lejos que tu radio (%s m).",
     "Está mais longe que o seu raio (%s m).",
     "Leży dalej niż twój zasięg (%s m).",
     "Дальше вашего радиуса (%s м).",
     "Далі за ваш радіус (%s м).",
     "Yarıçapından (%s m) daha uzakta.",
     "範囲（%s m）の外にあります。",
     "범위(%s m) 밖에 있습니다.",
     "它在你的范围（%s 米）之外。",
     "它在你的範圍（%s 公尺）之外。",
     "อยู่ไกลกว่า\u200bรัศมีของคุณ (%s ม.)"},
    // WhyFull
    {"Auto Loot tried to take it. Is your backpack full?",
     "Auto-Loot hat es versucht. Ist dein Rucksack voll?",
     "Le butin automatique a essayé. Votre sac est-il plein ?",
     "Il bottino automatico ci ha provato. Lo zaino è pieno?",
     "El botín automático lo intentó. ¿Tu mochila está llena?",
     "O saque automático tentou pegar. Sua mochila está cheia?",
     "Automatyczne zbieranie próbowało to zabrać. Czy plecak jest pełny?",
     "Автосбор пытался это забрать. Рюкзак полон?",
     "Автозбирання намагалося це забрати. Рюкзак повний?",
     "Otomatik toplama almayı denedi. Sırt çantan dolu mu?",
     "自動回収を試みました。バックパックがいっぱいではありませんか？",
     "자동 획득을 시도했습니다. 배낭이 가득 찼나요?",
     "自动拾取已尝试拿取。你的背包满了吗？",
     "自動拾取已嘗試拿取。你的背包滿了嗎？",
     "เก็บอัตโนมัติ\u200bลองเก็บแล้ว กระเป๋าของคุณ\u200bเต็มหรือเปล่า"},
    // WhyTaken ((it rests while a window is open))
    {"It is picked up once you close this window.",
     "Wird aufgehoben, sobald du dieses Fenster schließt.",
     "Sera ramassé dès que vous fermerez cette fenêtre.",
     "Verrà raccolto appena chiudi questa finestra.",
     "Se recogerá en cuanto cierres esta ventana.",
     "Será pego assim que você fechar esta janela.",
     "Zostanie zebrane, gdy zamkniesz to okno.",
     "Будет подобрано, когда вы закроете это окно.",
     "Буде підібрано, коли ви закриєте це вікно.",
     "Bu pencereyi kapattığında toplanır.",
     "このウィンドウを閉じると拾います。",
     "이 창을 닫으면 줍습니다.",
     "关闭此窗口后会拾取。",
     "關閉此視窗後會拾取。",
     "จะเก็บให้\u200bเมื่อคุณปิดหน้าต่างนี้"},
    // WhyTaming
    {"Paused while you tame an animal.",
     "Ruht, solange du ein Tier zähmst.",
     "En pause pendant le domptage.",
     "In pausa mentre domi un animale.",
     "En pausa mientras domas un animal.",
     "Pausado enquanto você doma um animal.",
     "Wstrzymane podczas oswajania.",
     "Пауза на время приручения.",
     "Пауза на час приручення.",
     "Evcilleştirme bitene kadar bekler.",
     "飼いならしている間は休みます。",
     "길들이는 동안 쉽니다.",
     "驯服动物时暂停。",
     "馴服動物時暫停。",
     "หยุดพักขณะคุณ\u200bฝึกสัตว์"},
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
int g_gameLang = -1;       // the language of the game's own text, once seen
ULONGLONG g_lookAt = 0;    // when that text is looked at next
unsigned g_version = 1;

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

// The ini first, then the game's own text, then (while that can't be read) Steam.
void Decide()
{
    if (g_decided)
        return;
    char from[64] = "autoloot.ini";
    int lang = FromCode(g_override);
    if (lang < 0 && g_gameLang >= 0) {
        lang = g_gameLang;
        strcpy_s(from, "the game's text");
    } else if (lang < 0) {
        const char* steam = SteamGameLanguage();
        if (!steam)
            return; // ask again next time
        lang = (std::max)(FromCode(steam), 0);
        sprintf_s(from, "Steam: %.40s", steam);
    }
    g_decided = true;
    if (lang != g_lang)
        ++g_version;
    g_lang = lang;
    static char logged[96]; // decided again whenever something it goes by changes, mostly to the same
    char line[96];
    sprintf_s(line, "language: %s (%s)", kSteamCodes[g_lang], from);
    if (strcmp(line, logged) != 0)
        Log("%s", strcpy(logged, line));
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

bool FollowGameText(greeneye::gamelang::ReadFn read)
{
    const ULONGLONG now = GetTickCount64();
    if (now < g_lookAt)
        return false;
    g_lookAt = now + 2000;
    const int shown = greeneye::gamelang::Language(read);
    if (shown < 0 || shown == g_gameLang)
        return false; // no text up: what it was last still holds
    const bool changed = g_gameLang >= 0;
    g_gameLang = shown;
    g_decided = false;
    if (changed)
        ++g_version; // also with a language named in the ini: the game's own words among the mod's
    return changed;
}

unsigned Version()
{
    Decide();
    return g_version;
}

} // namespace lang
