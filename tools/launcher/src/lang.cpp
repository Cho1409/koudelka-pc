// Tabela de traduções do launcher: inglês (texto-fonte), português do Brasil,
// japonês, russo e chinês simplificado. Para traduzir uma frase nova, acrescente
// uma linha; o que faltar aparece em inglês.
#include "lang.hpp"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <unordered_map>

namespace {

struct Row { const char* en; const char* pt; const char* ja; const char* ru; const char* zh; };

const Row kRows[] = {
// ---- moldura e páginas
{"Home", "Início", "ホーム", "Главная", "主页"},
{"Discs", "Discos", "ディスク", "Диски", "光盘"},
{"Saves", "Saves", "セーブ", "Сохранения", "存档"},
{"Graphics", "Gráficos", "グラフィック", "Графика", "图形"},
{"Sound", "Som", "サウンド", "Звук", "音频"},
{"Controls", "Controles", "操作", "Управление", "操作"},
{"Cheats", "Cheats", "チート", "Читы", "作弊码"},
{"Mods", "Mods", "MOD", "Моды", "模组"},
{"About", "Sobre", "このソフトについて", "О программе", "关于"},
{"Install", "Instalação", "インストール", "Установка", "安装"},
{"Language", "Idioma", "言語", "Язык", "语言"},
{"Quit", "Sair", "終了", "Выход", "退出"},
{"Save", "Salvar", "保存", "Сохранить", "保存"},
{"Play", "Jogar", "プレイ", "Играть", "开始游戏"},
{"Settings saved.", "Configurações salvas.", "設定を保存しました。", "Настройки сохранены.", "设置已保存。"},
{"Save failed.", "Falha ao salvar.", "保存に失敗しました。", "Не удалось сохранить.", "保存失败。"},
{"installing", "instalando", "インストール中", "установка", "正在安装"},
{"Game default", "Padrão do jogo", "ゲームの既定値", "По умолчанию", "游戏默认"},
{"Off", "Desligado", "オフ", "Выкл.", "关"},
{"On", "Ligado", "オン", "Вкл.", "开"},
{"Warning: could not save all settings.", "Atenção: não foi possível salvar todas as configurações.",
 "警告：一部の設定を保存できませんでした。", "Внимание: не удалось сохранить все настройки.", "警告：部分设置未能保存。"},
{"KoudelkaPC.exe not found in this folder.", "KoudelkaPC.exe não foi encontrado nesta pasta.",
 "このフォルダに KoudelkaPC.exe が見つかりません。", "KoudelkaPC.exe не найден в этой папке.", "此文件夹中找不到 KoudelkaPC.exe。"},
{"Failed to start the game (error %d).", "Falha ao iniciar o jogo (erro %d).",
 "ゲームを起動できませんでした（エラー %d）。", "Не удалось запустить игру (ошибка %d).", "无法启动游戏（错误 %d）。"},
{"Open", "Abrir", "開く", "Открыть", "打开"},
{"Cancel", "Cancelar", "キャンセル", "Отмена", "取消"},

// ---- início
{"Wales, 1898. The Nemeton monastery keeps its dead.", "País de Gales, 1898. O mosteiro de Nemeton guarda seus mortos.",
 "1898年、ウェールズ。ネメトン修道院は死者を手放さない。", "Уэльс, 1898 год. Монастырь Неметон хранит своих мертвецов.",
 "1898年，威尔士。内梅顿修道院不肯放走它的亡者。"},
{"Boot disc", "Disco inicial", "起動ディスク", "Стартовый диск", "启动光盘"},
{"Disc %d", "Disco %d", "ディスク %d", "Диск %d", "光盘 %d"},
{"ready", "pronto", "準備完了", "готов", "就绪"},
{"not found", "não encontrado", "見つかりません", "не найден", "未找到"},
{"Memory cards", "Memory cards", "メモリーカード", "Карты памяти", "记忆卡"},
{"%d file(s), %d save(s)", "%d arquivo(s), %d save(s)", "ファイル %d 個、セーブ %d 件", "файлов: %d, сохранений: %d", "%d 个文件，%d 个存档"},
{"Internal resolution", "Resolução interna", "内部解像度", "Внутреннее разрешение", "内部分辨率"},
{"Executable", "Executável", "実行ファイル", "Исполняемый файл", "可执行文件"},
{"In game, F10 or Ctrl+L opens the menu (disc swap, save state, video). The game only writes to the memory card in rooms marked [S].",
 "Durante o jogo, F10 ou Ctrl+L abre o menu (troca de disco, salvar estado, vídeo). O jogo só grava no memory card nas salas marcadas com [S].",
 "ゲーム中は F10 または Ctrl+L でメニューを開けます（ディスク交換、ステートセーブ、映像）。メモリーカードへのセーブは [S] の付いた部屋でのみ行えます。",
 "Во время игры F10 или Ctrl+L открывает меню (смена диска, сохранение состояния, видео). Игра записывает на карту памяти только в комнатах с пометкой [S].",
 "游戏中按 F10 或 Ctrl+L 打开菜单（换盘、即时存档、画面）。游戏只能在标有 [S] 的房间写入记忆卡。"},

// ---- discos
{"Koudelka spans 4 discs. Choose which one the game starts from.", "Koudelka tem 4 discos. Escolha por qual deles o jogo começa.",
 "Koudelka はディスク4枚組です。起動するディスクを選んでください。", "Koudelka занимает 4 диска. Выберите, с какого начинать игру.",
 "Koudelka 共有 4 张光盘。请选择从哪张光盘启动。"},
{"Boot", "Inicial", "起動", "Старт", "启动"},
{"Disc", "Disco", "ディスク", "Диск", "光盘"},
{"Serial", "Serial", "シリアル", "Серийный №", "编号"},
{"File", "Arquivo", "ファイル", "Файл", "文件"},
{"found", "encontrado", "あり", "найден", "已找到"},
{"missing", "faltando", "なし", "отсутствует", "缺失"},
{"Changing discs during play", "Troca de disco durante o jogo", "プレイ中のディスク交換", "Смена диска во время игры", "游戏中换盘"},
{"When the story asks for the next disc, open the menu with F10 or Ctrl+L and pick the requested disc. There is no need to close the game. Starting from another disc is only useful to continue a save that is already on it.",
 "Quando a história pedir o próximo disco, abra o menu com F10 ou Ctrl+L e escolha o disco pedido. Não é preciso fechar o jogo. Começar por outro disco só serve para continuar um save que já está nele.",
 "物語で次のディスクを求められたら、F10 または Ctrl+L でメニューを開き、指定のディスクを選んでください。ゲームを終了する必要はありません。別のディスクから起動するのは、そのディスクのセーブを続ける場合だけです。",
 "Когда сюжет попросит следующий диск, откройте меню клавишей F10 или Ctrl+L и выберите нужный диск. Закрывать игру не нужно. Начинать с другого диска имеет смысл только для продолжения сохранения, сделанного на нём.",
 "当剧情要求插入下一张光盘时，按 F10 或 Ctrl+L 打开菜单并选择所需光盘，无需关闭游戏。从其他光盘启动只用于继续该光盘上的存档。"},
{"Open disc folder", "Abrir pasta dos discos", "ディスクフォルダを開く", "Открыть папку дисков", "打开光盘文件夹"},

// ---- saves
{"Game memory cards (saves folder). Make backups before taking risks.", "Memory cards do jogo (pasta saves). Faça backups antes de arriscar.",
 "ゲームのメモリーカード（saves フォルダ）。危険な操作の前にはバックアップを。", "Карты памяти игры (папка saves). Делайте резервные копии, прежде чем рисковать.",
 "游戏记忆卡（saves 文件夹）。进行有风险的操作前请先备份。"},
{"Back up the cards automatically every time I click Play", "Fazer backup automático dos cartões sempre que eu clicar em Jogar",
 "「プレイ」を押すたびにカードを自動でバックアップする", "Автоматически делать копию карт при каждом нажатии «Играть»", "每次点击“开始游戏”时自动备份记忆卡"},
{"Refresh", "Atualizar", "更新", "Обновить", "刷新"},
{"Open saves folder", "Abrir pasta de saves", "セーブフォルダを開く", "Открыть папку сохранений", "打开存档文件夹"},
{"Open backups", "Abrir backups", "バックアップを開く", "Открыть резервные копии", "打开备份"},
{"No memory card yet. It is created the first time the game saves.", "Nenhum memory card ainda. Ele é criado na primeira vez que o jogo grava.",
 "メモリーカードはまだありません。ゲームが初めてセーブしたときに作られます。", "Карт памяти пока нет. Карта создаётся при первом сохранении в игре.",
 "还没有记忆卡。游戏第一次存档时会自动创建。"},
{"File not recognized as a 128 KB memory card.", "Arquivo não reconhecido como memory card de 128 KB.",
 "128 KB のメモリーカードとして認識できないファイルです。", "Файл не распознан как карта памяти на 128 КБ.", "无法识别为 128 KB 记忆卡的文件。"},
{"%d save(s), %d of 15 blocks free", "%d save(s), %d bloco(s) livre(s) de 15", "セーブ %d 件、空きブロック %d / 15", "сохранений: %d, свободно блоков: %d из 15", "%d 个存档，空闲 %d / 15 块"},
{"Saved game", "Jogo salvo", "セーブデータ", "Сохранение", "存档"},
{"Block", "Bloco", "ブロック", "Блок", "块"},
{"Size", "Tamanho", "サイズ", "Размер", "大小"},
{"%d block(s)", "%d bloco(s)", "%d ブロック", "блоков: %d", "%d 块"},
{"Back up now", "Fazer backup agora", "今すぐバックアップ", "Сделать копию", "立即备份"},
{"Backup failed.", "Falha no backup.", "バックアップに失敗しました。", "Не удалось сделать копию.", "备份失败。"},
{"Backup saved to saves/backups/%s", "Backup salvo em saves/backups/%s", "バックアップを saves/backups/%s に保存しました", "Копия сохранена в saves/backups/%s", "备份已保存到 saves/backups/%s"},
{"Restore a backup...", "Restaurar um backup...", "バックアップから復元...", "Восстановить копию...", "从备份恢复..."},
{"No backups of this card.", "Nenhum backup deste cartão.", "このカードのバックアップはありません。", "Копий этой карты нет.", "此记忆卡没有备份。"},
{"Restore backup?", "Restaurar backup?", "バックアップを復元しますか？", "Восстановить копию?", "恢复备份？"},
{"Replace %s with\n%s?", "Substituir %s por\n%s?", "%s を\n%s で置き換えますか？", "Заменить %s на\n%s?", "将 %s 替换为\n%s？"},
{"The current card is backed up first, so you can undo this.", "Antes é feito um backup do cartão atual, então dá para desfazer.",
 "現在のカードは先にバックアップされるので、元に戻せます。", "Сначала создаётся копия текущей карты, так что это можно отменить.", "会先备份当前记忆卡，因此可以撤销。"},
{"Restore", "Restaurar", "復元", "Восстановить", "恢复"},
{"Restore failed.", "Falha ao restaurar.", "復元に失敗しました。", "Не удалось восстановить.", "恢复失败。"},
{"Backup restored.", "Backup restaurado.", "バックアップを復元しました。", "Копия восстановлена.", "备份已恢复。"},

// ---- gráficos
{"Resolution, window and filters. Changes apply the next time the game starts.", "Resolução, janela e filtros. As mudanças valem na próxima vez que o jogo abrir.",
 "解像度、ウィンドウ、フィルター。変更は次回のゲーム起動時に反映されます。", "Разрешение, окно и фильтры. Изменения вступят в силу при следующем запуске игры.",
 "分辨率、窗口和滤镜。更改将在下次启动游戏时生效。"},
{"Presets:", "Predefinições:", "プリセット：", "Пресеты:", "预设："},
{"Original", "Original", "オリジナル", "Оригинал", "原版"},
{"Balanced", "Equilibrado", "バランス", "Сбалансированный", "均衡"},
{"High", "Alto", "高画質", "Высокий", "高画质"},
{"Display", "Tela", "画面", "Экран", "显示"},
{"Renderer", "Renderizador", "レンダラー", "Рендерер", "渲染器"},
{"OpenGL is the default and the most tested with Koudelka. Vulkan usually has less latency; Software is the reference mode and is slow.",
 "OpenGL é o padrão e o mais testado com Koudelka. Vulkan costuma ter menos latência; Software é o modo de referência e é lento.",
 "OpenGL が既定で、Koudelka で最も検証されています。Vulkan は遅延が少ない傾向があり、Software は基準用のモードで低速です。",
 "OpenGL используется по умолчанию и лучше всего проверен с Koudelka. У Vulkan обычно меньше задержка; Software — эталонный режим, он медленный.",
 "OpenGL 为默认选项，也是与 Koudelka 测试最充分的。Vulkan 通常延迟更低；Software 是参考模式，速度较慢。"},
{"Display mode", "Modo de exibição", "表示モード", "Режим экрана", "显示模式"},
{"Window", "Janela", "ウィンドウ", "Окно", "窗口"},
{"Fullscreen (borderless)", "Tela cheia (sem borda)", "ボーダーレス全画面", "Полный экран (без рамки)", "全屏（无边框）"},
{"Exclusive fullscreen", "Tela cheia exclusiva", "排他的フルスクリーン", "Эксклюзивный полный экран", "独占全屏"},
{"Window size", "Tamanho da janela", "ウィンドウサイズ", "Размер окна", "窗口大小"},
{"Vertical sync", "Sincronização vertical", "垂直同期", "Вертикальная синхронизация", "垂直同步"},
{"Image", "Imagem", "画質", "Изображение", "图像"},
{"Native (320x240)", "Nativa (320x240)", "ネイティブ (320x240)", "Родное (320x240)", "原生 (320x240)"},
{"Renders the 3D models at a higher resolution. Koudelka's backgrounds are pre-rendered and stay at 320x240.",
 "Renderiza os modelos 3D em resolução maior. Os cenários de Koudelka são pré-renderizados e continuam em 320x240.",
 "3D モデルを高い解像度で描画します。Koudelka の背景はプリレンダリングのため 320x240 のままです。",
 "Отрисовывает 3D-модели в более высоком разрешении. Фоны Koudelka заранее отрендерены и остаются 320x240.",
 "以更高分辨率渲染 3D 模型。Koudelka 的背景为预渲染，仍保持 320x240。"},
{"Geometry correction (PGXP)", "Correção de geometria (PGXP)", "ジオメトリ補正 (PGXP)", "Коррекция геометрии (PGXP)", "几何校正 (PGXP)"},
{"Removes the wobble from 3D polygons.", "Elimina o tremor dos polígonos 3D.", "3D ポリゴンの揺れを取り除きます。", "Убирает дрожание 3D-полигонов.", "消除 3D 多边形的晃动。"},
{"Texture perspective", "Perspectiva das texturas", "テクスチャの遠近補正", "Перспектива текстур", "纹理透视校正"},
{"Fixes textures that warp on 3D floors and walls.", "Corrige as texturas que entortam no chão e nas paredes 3D.",
 "3D の床や壁でゆがむテクスチャを補正します。", "Исправляет искажение текстур на 3D-полу и стенах.", "修正 3D 地面和墙壁上扭曲的纹理。"},
{"Image smoothing", "Suavização da imagem", "画像のスムージング", "Сглаживание изображения", "图像平滑"},
{"Sharp (pixels)", "Nítida (pixels)", "シャープ（ピクセル）", "Чёткое (пиксели)", "锐利（像素）"},
{"Smooth (linear)", "Suave (linear)", "なめらか（リニア）", "Плавное (линейное)", "平滑（线性）"},
{"Texture filter", "Filtro de texturas", "テクスチャフィルター", "Фильтр текстур", "纹理过滤"},
{"Pixels (nearest)", "Pixels (nearest)", "ピクセル (nearest)", "Пиксели (nearest)", "像素 (nearest)"},
{"Bilinear", "Bilinear", "バイリニア", "Билинейный", "双线性"},
{"Stable bilinear (3D only)", "Bilinear estável (só 3D)", "安定バイリニア（3D のみ）", "Стабильный билинейный (3D)", "稳定双线性（仅 3D）"},
{"Video filter (FMV)", "Filtro dos vídeos (FMV)", "ムービーフィルター (FMV)", "Фильтр видео (FMV)", "视频滤镜 (FMV)"},
{"Sharp", "Nítido", "シャープ", "Чёткий", "锐利"},
{"Bicubic", "Bicúbico", "バイキュービック", "Бикубический", "双三次"},
{"Dithering", "Dithering", "ディザリング", "Дизеринг", "抖动"},
{"Fine", "Fino", "細かい", "Мелкий", "精细"},
{"The PS1 uses a dot pattern to simulate more colors. Fine makes the pattern less visible at high resolutions.",
 "O PS1 usa um padrão de pontos para simular mais cores. Fino deixa o padrão menos visível em resoluções altas.",
 "PS1 は点のパターンで色数を補っています。「細かい」は高解像度でパターンを目立たなくします。",
 "PS1 использует точечный узор, чтобы имитировать больше цветов. «Мелкий» делает узор менее заметным в высоком разрешении.",
 "PS1 使用点阵图案来模拟更多颜色。“精细”可在高分辨率下让图案不那么明显。"},
{"CRT filter", "Filtro CRT", "CRT フィルター", "CRT-фильтр", "CRT 滤镜"},
{"CRT TV", "TV CRT", "ブラウン管テレビ", "ЭЛТ-телевизор", "CRT 电视"},
{"Composite", "Composto", "コンポジット", "Композитный", "复合视频"},
{"Simulates a tube TV.", "Simula uma TV de tubo.", "ブラウン管テレビを再現します。", "Имитирует ЭЛТ-телевизор.", "模拟显像管电视。"},
{"Scanlines", "Scanlines", "スキャンライン", "Линии развёртки", "扫描线"},
{"Widescreen is not offered: the pre-rendered backgrounds only exist in 4:3.",
 "Widescreen não é oferecido: os cenários pré-renderizados só existem em 4:3.",
 "ワイドスクリーンには対応していません。プリレンダリング背景が 4:3 しかないためです。",
 "Широкоэкранного режима нет: заранее отрендеренные фоны существуют только в 4:3.",
 "不提供宽屏：预渲染背景只有 4:3 版本。"},

// ---- som
{"Audio volume and quality.", "Volume e qualidade do áudio.", "音量と音質。", "Громкость и качество звука.", "音量和音质。"},
{"Output", "Saída", "出力", "Вывод", "输出"},
{"Master volume", "Volume geral", "マスター音量", "Общая громкость", "主音量"},
{"Enhanced audio", "Áudio aprimorado", "高音質オーディオ", "Улучшенный звук", "增强音频"},
{"High-quality interpolation for the SPU (the PS1 sound chip). Makes music and voices cleaner.",
 "Interpolação de alta qualidade do SPU (o chip de som do PS1). Deixa a música e as vozes mais limpas.",
 "SPU（PS1 のサウンドチップ）の高品質補間。音楽と声がよりクリアになります。",
 "Высококачественная интерполяция SPU (звукового чипа PS1). Музыка и голоса звучат чище.",
 "SPU（PS1 音频芯片）的高质量插值，让音乐和语音更清晰。"},
{"The game's own sound options (stereo/mono, music and effects volume) are still in the in-game Config menu and are saved to the memory card.",
 "As opções de som do próprio jogo (estéreo/mono, volume de música e efeitos) continuam no menu Config dentro do jogo e ficam gravadas no memory card.",
 "ゲーム本体のサウンド設定（ステレオ/モノラル、音楽と効果音の音量）はゲーム内の Config メニューにあり、メモリーカードに保存されます。",
 "Собственные настройки звука игры (стерео/моно, громкость музыки и эффектов) по-прежнему находятся в меню Config внутри игры и сохраняются на карту памяти.",
 "游戏自带的声音选项（立体声/单声道、音乐和音效音量）仍在游戏内的 Config 菜单中，并保存在记忆卡上。"},

// ---- controles
{"Up", "Cima", "上", "Вверх", "上"},
{"Down", "Baixo", "下", "Вниз", "下"},
{"Left", "Esquerda", "左", "Влево", "左"},
{"Right", "Direita", "右", "Вправо", "右"},
{"X (confirm)", "X (confirmar)", "× (決定)", "Крест (подтвердить)", "叉（确认）"},
{"Circle", "Círculo", "○", "Круг", "圆圈"},
{"Square", "Quadrado", "□", "Квадрат", "方块"},
{"Triangle", "Triângulo", "△", "Треугольник", "三角"},
{"%s restored to default (save to keep it).", "%s voltou ao padrão (salve para gravar).",
 "%s を既定値に戻しました（保存すると確定します）。", "%s: восстановлено по умолчанию (сохраните, чтобы применить).", "%s 已恢复默认（保存后生效）。"},
{"Click a button and press the key or controller button. Esc cancels.", "Clique num botão e aperte a tecla ou o botão do controle. Esc cancela.",
 "ボタンをクリックし、キーかコントローラーのボタンを押してください。Esc でキャンセル。",
 "Щёлкните по кнопке, затем нажмите клавишу или кнопку геймпада. Esc — отмена.", "点击按钮后按下键盘按键或手柄按钮。按 Esc 取消。"},
{"Connected controllers: %d", "Controles conectados: %d", "接続中のコントローラー：%d", "Подключено геймпадов: %d", "已连接手柄：%d"},
{"PS1 button", "Botão do PS1", "PS1 のボタン", "Кнопка PS1", "PS1 按键"},
{"Keyboard", "Teclado", "キーボード", "Клавиатура", "键盘"},
{"Controller", "Controle", "コントローラー", "Геймпад", "手柄"},
{"press a key...", "aperte uma tecla...", "キーを押して...", "нажмите клавишу...", "请按键..."},
{"press on the controller...", "aperte no controle...", "コントローラーで押して...", "нажмите на геймпаде...", "请按手柄..."},
{"Right-click a key to leave the input unbound.", "Clique com o botão direito numa tecla para deixá-la sem atribuição.",
 "キーを右クリックすると割り当てを解除します。", "Щелчок правой кнопкой по клавише снимает назначение.", "右键点击按键可取消绑定。"},
{"Analog stick dead zone", "Zona morta do analógico", "アナログスティックのデッドゾーン", "Мёртвая зона стика", "摇杆死区"},
{"Restore default keyboard", "Restaurar teclado padrão", "キーボードを既定に戻す", "Сбросить клавиатуру", "恢复默认键盘"},
{"Restore default controller", "Restaurar controle padrão", "コントローラーを既定に戻す", "Сбросить геймпад", "恢复默认手柄"},

// ---- cheats
{"PS1 GameShark / Action Replay codes (US version, SLUS-01051).", "Códigos GameShark / Action Replay do PS1 (versão americana, SLUS-01051).",
 "PS1 の GameShark / Action Replay コード（北米版、SLUS-01051）。", "Коды GameShark / Action Replay для PS1 (американская версия, SLUS-01051).",
 "PS1 GameShark / Action Replay 代码（美版，SLUS-01051）。"},
{"Turn a cheat on, then start the game: codes apply from the next game start. Turning on a cheat turns off any other cheat that changes the same values. The Cheat Codes mod (Mods page) must stay on.",
 "Ative um cheat e inicie o jogo: os códigos valem a partir da próxima vez que o jogo começar. Ativar um cheat desativa os outros que mudam os mesmos valores. O mod Cheat Codes (página Mods) precisa ficar ligado.",
 "チートをオンにしてからゲームを起動してください。コードは次回のゲーム起動から有効になります。チートをオンにすると、同じ値を変更する他のチートはオフになります。Cheat Codes MOD（MOD ページ）はオンのままにしてください。",
 "Включите чит и запустите игру: коды действуют со следующего запуска игры. При включении чита отключаются другие читы, меняющие те же значения. Мод Cheat Codes (страница «Моды») должен оставаться включённым.",
 "开启作弊码后启动游戏：代码从下次启动游戏时生效。开启一个作弊码会关闭修改相同数值的其他作弊码。“Cheat Codes”模组（模组页面）必须保持开启。"},
{"invalid format", "formato inválido", "形式が正しくありません", "неверный формат", "格式无效"},
{"Remove", "Remover", "削除", "Удалить", "删除"},
{"+ New code", "+ Novo código", "+ 新しいコード", "+ Новый код", "+ 新代码"},
{"New code", "Novo código", "新しいコード", "Новый код", "新代码"},
{"Open cheats.txt", "Abrir cheats.txt", "cheats.txt を開く", "Открыть cheats.txt", "打开 cheats.txt"},

// ---- mods
{"psxrecomp mod packages. To install one, put its folder in mods/installed.", "Pacotes de mods do psxrecomp. Para instalar um, coloque a pasta dele em mods/installed.",
 "psxrecomp の MOD パッケージ。フォルダを mods/installed に置くとインストールされます。",
 "Пакеты модов psxrecomp. Чтобы установить мод, положите его папку в mods/installed.",
 "psxrecomp 模组包。安装时将其文件夹放入 mods/installed。"},
{"Open mods folder", "Abrir pasta de mods", "MOD フォルダを開く", "Открыть папку модов", "打开模组文件夹"},
{"Scan again", "Procurar de novo", "再スキャン", "Искать снова", "重新扫描"},
{"No mods found.", "Nenhum mod encontrado.", "MOD が見つかりません。", "Моды не найдены.", "未找到模组。"},
{"by %s", "por %s", "作者：%s", "автор: %s", "作者：%s"},
{"(installed)", "(instalado)", "（インストール済み）", "(установлен)", "（已安装）"},
{"(bundled)", "(incluso)", "（同梱）", "(в комплекте)", "（内置）"},

// ---- sobre
{"This port, and where your files and settings live.", "Este port e onde ficam seus arquivos e configurações.",
 "この移植版と、ファイルや設定の保存場所。", "Об этом порте и о том, где лежат ваши файлы и настройки.", "关于本移植版，以及文件和设置的位置。"},
{"Koudelka PC is a free, open-source project made for the community. I develop and maintain it in my free time. If you enjoy the project and want to support its development, star it on GitHub, report the bugs you find or contribute code.",
 "Koudelka PC é um projeto livre e de código aberto, feito para a comunidade. Eu o desenvolvo e mantenho no meu tempo livre. Se você gosta do projeto e quer apoiar o desenvolvimento, deixe uma estrela no GitHub, relate os bugs que encontrar ou contribua com código.",
 "Koudelka PC はコミュニティのために作られた、無料のオープンソースプロジェクトです。私が空いた時間に開発・保守しています。気に入っていただけたら、GitHub でスターを付けたり、見つけたバグを報告したり、コードで貢献したりして応援してください。",
 "Koudelka PC — свободный проект с открытым исходным кодом, созданный для сообщества. Я разрабатываю и поддерживаю его в свободное время. Если вам нравится проект и вы хотите поддержать его развитие, поставьте звезду на GitHub, сообщайте о найденных ошибках или присылайте код.",
 "Koudelka PC 是为社区打造的免费开源项目，由我利用业余时间开发和维护。如果你喜欢这个项目并想支持它的开发，欢迎在 GitHub 上给项目加星、报告发现的问题或贡献代码。"},
{"GitHub project", "Projeto no GitHub", "GitHub のプロジェクト", "Проект на GitHub", "GitHub 项目"},
{"Report a bug", "Relatar um bug", "バグを報告", "Сообщить об ошибке", "报告问题"},
{"The project", "O projeto", "プロジェクトについて", "О проекте", "项目简介"},
{"Static recompilation of Koudelka (PlayStation, 1999) for PC. The game's code is translated to C and compiled on your own PC from your disc: this launcher includes no game data. Fan project, non-profit and not affiliated with SNK, Sacnoth or Sony. Koudelka is a trademark of its respective owners.",
 "Recompilação estática de Koudelka (PlayStation, 1999) para PC. O código do jogo é traduzido para C e compilado no seu próprio PC, a partir do seu disco: este launcher não traz nenhum dado do jogo. Projeto de fã, sem fins lucrativos e sem ligação com a SNK, a Sacnoth ou a Sony. Koudelka é marca de seus respectivos proprietários.",
 "Koudelka（PlayStation、1999年）の PC 向け静的リコンパイルです。ゲームのコードを C に変換し、あなたのディスクからあなたの PC 上でコンパイルします。このランチャーにゲームのデータは一切含まれていません。非営利のファンプロジェクトであり、SNK、Sacnoth、Sony とは関係ありません。Koudelka は各権利者の商標です。",
 "Статическая перекомпиляция Koudelka (PlayStation, 1999) для ПК. Код игры переводится на C и компилируется на вашем ПК с вашего диска: этот лаунчер не содержит данных игры. Некоммерческий фанатский проект, не связанный с SNK, Sacnoth или Sony. Koudelka — товарный знак соответствующих правообладателей.",
 "Koudelka（PlayStation，1999）的 PC 静态重编译版。游戏代码会被转换为 C，并在你的电脑上用你的光盘编译：本启动器不包含任何游戏数据。这是非营利的爱好者项目，与 SNK、Sacnoth 或 Sony 无关。Koudelka 是其各自所有者的商标。"},
{"Versions", "Versões", "バージョン", "Версии", "版本"},
{"Launcher", "Launcher", "ランチャー", "Лаунчер", "启动器"},
{"Game", "Jogo", "ゲーム", "Игра", "游戏"},
{"built on %s", "compilado em %s", "%s にビルド", "собрано %s", "构建于 %s"},
{"not installed yet", "ainda não instalado", "まだインストールされていません", "ещё не установлена", "尚未安装"},
{"Folders and files", "Pastas e arquivos", "フォルダとファイル", "Папки и файлы", "文件夹和文件"},
{"Game folder", "Pasta do jogo", "ゲームフォルダ", "Папка игры", "游戏文件夹"},
{"Settings", "Configurações", "設定", "Настройки", "设置"},
{"Credits", "Créditos", "クレジット", "Благодарности", "致谢"},
{"Built with psxrecomp and recomp-ui (RetroPortingToolkit), Dear ImGui, SDL3, libchdr and OpenBIOS. Inspired by Dino Crisis Modern Edition, Parasite Eve PC and Dragon's Crown Pro PC. Original launcher backgrounds. Third-party licenses are in the setup/source folder.",
 "Feito com psxrecomp e recomp-ui (RetroPortingToolkit), Dear ImGui, SDL3, libchdr e OpenBIOS. Inspirado em Dino Crisis Modern Edition, Parasite Eve PC e Dragon's Crown Pro PC. Fundos originais feitos para o launcher. As licenças de terceiros estão na pasta setup/source.",
 "psxrecomp と recomp-ui（RetroPortingToolkit）、Dear ImGui、SDL3、libchdr、OpenBIOS を使用しています。Dino Crisis Modern Edition、Parasite Eve PC、Dragon's Crown Pro PC に触発されました。ランチャーの背景はオリジナルです。サードパーティのライセンスは setup/source フォルダにあります。",
 "Сделано с psxrecomp и recomp-ui (RetroPortingToolkit), Dear ImGui, SDL3, libchdr и OpenBIOS. Вдохновлено Dino Crisis Modern Edition, Parasite Eve PC и Dragon's Crown Pro PC. Оригинальные фоны лаунчера. Лицензии сторонних компонентов — в папке setup/source.",
 "使用 psxrecomp 与 recomp-ui（RetroPortingToolkit）、Dear ImGui、SDL3、libchdr 和 OpenBIOS 制作。灵感来自 Dino Crisis Modern Edition、Parasite Eve PC 和 Dragon's Crown Pro PC。启动器背景为原创。第三方许可证位于 setup/source 文件夹。"},

// ---- atalhos, avanço rápido, save states e relatório
{"Save state: %s saves, %s loads. Fast forward: %s.", "Save state: %s salva, %s carrega. Avanço rápido: %s.",
 "ステートセーブ：%s で保存、%s でロード。早送り：%s。", "Сохранение состояния: %s — сохранить, %s — загрузить. Ускорение: %s.",
 "即时存档：%s 保存，%s 读取。快进：%s。"},
{"Game hotkeys", "Atalhos do jogo", "ゲーム中のホットキー", "Горячие клавиши игры", "游戏快捷键"},
{"Keys that work while playing. Click to change (Ctrl, Alt and Shift combinations work), right-click to leave a hotkey unbound.",
 "Teclas que funcionam durante o jogo. Clique para trocar (combinações com Ctrl, Alt e Shift funcionam); clique com o botão direito para deixar sem tecla.",
 "プレイ中に使えるキーです。クリックで変更（Ctrl・Alt・Shift との組み合わせも可）、右クリックで割り当てを解除します。",
 "Клавиши, работающие во время игры. Нажмите, чтобы изменить (можно с Ctrl, Alt и Shift); правый щелчок снимает назначение.",
 "游戏中可用的按键。点击即可更改（支持 Ctrl、Alt、Shift 组合），右键单击可取消绑定。"},
{"Action", "Ação", "操作", "Действие", "操作"},
{"default", "padrão", "既定", "по умолчанию", "默认"},
{"also used by %s", "já usada por %s", "%s と重複", "уже занята: %s", "与 %s 冲突"},
{"The comma key cannot be used as a hotkey.", "A tecla vírgula não pode ser usada como atalho.", "コンマキーはホットキーに使えません。", "Клавишу «запятая» нельзя назначить.", "逗号键不能用作快捷键。"},
{"%d file(s) could not be copied into the report.", "%d arquivo(s) não puderam ser copiados para o relatório.", "%d 個のファイルをレポートにコピーできませんでした。", "Не удалось скопировать в отчёт файлов: %d.", "有 %d 个文件未能复制到报告中。"},
{"Could not delete the save state.", "Não consegui apagar o save state.", "ステートセーブを削除できませんでした。", "Не удалось удалить сохранённое состояние.", "无法删除即时存档。"},
{"Restore default hotkeys", "Restaurar atalhos padrão", "ホットキーを既定に戻す", "Сбросить горячие клавиши", "恢复默认快捷键"},
{"Quick save state", "Salvar estado rápido", "クイックセーブ", "Быстрое сохранение", "快速存档"},
{"Quick load state", "Carregar estado rápido", "クイックロード", "Быстрая загрузка", "快速读档"},
{"Save state slots", "Slots de save state", "ステートセーブのスロット", "Слоты состояний", "即时存档栏位"},
{"Rewind (hold)", "Voltar no tempo (segurar)", "巻き戻し（長押し）", "Перемотка назад (удерживать)", "倒带（按住）"},
{"Fast forward (hold)", "Avanço rápido (segurar)", "早送り（長押し）", "Ускорение (удерживать)", "快进（按住）"},
{"Fast forward on/off", "Avanço rápido liga/desliga", "早送り オン／オフ", "Ускорение вкл./выкл.", "快进 开/关"},
{"In-game menu", "Menu do jogo", "ゲーム内メニュー", "Внутриигровое меню", "游戏内菜单"},
{"Fullscreen", "Tela cheia", "全画面", "Полный экран", "全屏"},
{"Show FPS", "Mostrar FPS", "FPS を表示", "Показать FPS", "显示 FPS"},
{"Scanlines on/off", "Scanlines liga/desliga", "スキャンライン オン／オフ", "Строки развёртки вкл./выкл.", "扫描线 开/关"},
{"Volume up", "Aumentar volume", "音量を上げる", "Громче", "增大音量"},
{"Volume down", "Diminuir volume", "音量を下げる", "Тише", "减小音量"},
{"Fast forward", "Avanço rápido", "早送り", "Ускорение", "快进"},
{"Speed", "Velocidade", "速度", "Скорость", "速度"},
{"Fast-forward key", "Tecla de avanço rápido", "早送りキー", "Клавиша ускорения", "快进键"},
{"Hold the key", "Segurar a tecla", "押している間", "Удерживать клавишу", "按住按键"},
{"Press to turn on and off", "Apertar para ligar e desligar", "押すたびにオン／オフ", "Нажатие включает и выключает", "按一次开、再按一次关"},
{"Hold: the game runs faster while the key is held. Press to turn on and off: each press switches it.",
 "Segurar: o jogo acelera enquanto a tecla estiver apertada. Apertar para ligar e desligar: cada toque alterna.",
 "押している間：キーを押している間だけ速くなります。押すたびにオン／オフ：押すごとに切り替わります。",
 "Удерживать: игра ускоряется, пока клавиша нажата. Нажатие включает и выключает: каждое нажатие переключает.",
 "按住：按住按键时游戏加速。按一次开、再按一次关：每按一次切换一次。"},
{"Save states", "Save states", "ステートセーブ", "Сохранения состояний", "即时存档"},
{"A save state stores the exact moment, anywhere in the game: %s saves, %s loads, %s opens the slots. Use memory card saves for your real progress: a state may not load after the game is rebuilt or updated.",
 "Um save state guarda o momento exato, em qualquer lugar do jogo: %s salva, %s carrega, %s abre os slots. Use os saves do memory card para o progresso de verdade: um state pode não carregar depois que o jogo for recompilado ou atualizado.",
 "ステートセーブはゲームのどこでもその瞬間をそのまま保存します：%s で保存、%s でロード、%s でスロットを開きます。普段の進行はメモリーカードにセーブしてください。ゲームを再ビルドまたは更新すると、ステートを読み込めなくなることがあります。",
 "Сохранение состояния запоминает точный момент в любом месте игры: %s — сохранить, %s — загрузить, %s — слоты. Основной прогресс храните на карте памяти: после пересборки или обновления игры состояние может не загрузиться.",
 "即时存档可在游戏任意位置保存当前这一刻：%s 保存，%s 读取，%s 打开存档栏位。真正的进度请用记忆卡存档：重新编译或更新游戏后，即时存档可能无法读取。"},
{"Rewind", "Voltar no tempo", "巻き戻し", "Перемотка назад", "倒带"},
{"Keeps the last moments in memory: hold the Rewind key to go back in time. Uses some extra memory and CPU.",
 "Guarda os últimos momentos na memória: segure a tecla de voltar no tempo para recuar. Usa um pouco mais de memória e CPU.",
 "直前の場面をメモリーに保持します。巻き戻しキーを長押しすると時間を戻せます。メモリーと CPU を少し多く使います。",
 "Хранит последние моменты в памяти: удерживайте клавишу перемотки, чтобы вернуться назад. Требует немного больше памяти и процессора.",
 "在内存中保留最近的画面：按住倒带键即可回到过去。会多占用一些内存和 CPU。"},
{"Rewind buffer", "Memória do rewind", "巻き戻しバッファ", "Буфер перемотки", "倒带缓冲"},
{"Capture", "Captura", "記録間隔", "Шаг записи", "记录间隔"},
{"Buffer x capture = how far back you can go. 50 steps every 15 frames is about 12 seconds.",
 "Memória x captura = quanto dá para voltar. 50 passos a cada 15 quadros dá uns 12 segundos.",
 "バッファ × 記録間隔 ＝ 戻れる長さ。15 フレームごとに 50 ステップで約 12 秒です。",
 "Буфер × запись = насколько далеко можно вернуться. 50 шагов каждые 15 кадров — около 12 секунд.",
 "缓冲 × 记录间隔 = 可回退的时长。每 15 帧记录一次、共 50 步，约 12 秒。"},
{"50 steps", "50 passos", "50 ステップ", "50 шагов", "50 步"},
{"100 steps", "100 passos", "100 ステップ", "100 шагов", "100 步"},
{"150 steps", "150 passos", "150 ステップ", "150 шагов", "150 步"},
{"200 steps", "200 passos", "200 ステップ", "200 шагов", "200 步"},
{"Every frame", "A cada quadro", "毎フレーム", "Каждый кадр", "每帧"},
{"Every 4 frames", "A cada 4 quadros", "4 フレームごと", "Каждые 4 кадра", "每 4 帧"},
{"Every 8 frames", "A cada 8 quadros", "8 フレームごと", "Каждые 8 кадров", "每 8 帧"},
{"Every 12 frames", "A cada 12 quadros", "12 フレームごと", "Каждые 12 кадров", "每 12 帧"},
{"Every 15 frames", "A cada 15 quadros", "15 フレームごと", "Каждые 15 кадров", "每 15 帧"},
{"Open states folder", "Abrir pasta dos states", "ステートのフォルダーを開く", "Открыть папку состояний", "打开即时存档文件夹"},
{"No save states yet.", "Nenhum save state ainda.", "ステートセーブはまだありません。", "Сохранённых состояний пока нет.", "还没有即时存档。"},
{"Slot", "Slot", "スロット", "Слот", "栏位"},
{"Saved on", "Salvo em", "保存日時", "Сохранено", "保存时间"},
{"Quick", "Rápido", "クイック", "Быстрое", "快速"},
{"Delete", "Apagar", "削除", "Удалить", "删除"},
{"Delete save state?", "Apagar o save state?", "ステートセーブを削除しますか？", "Удалить сохранённое состояние?", "删除此即时存档？"},
{"This cannot be undone. Memory card saves are not affected.", "Não dá para desfazer. Os saves do memory card não são afetados.",
 "元に戻せません。メモリーカードのセーブには影響しません。", "Это нельзя отменить. Сохранения на карте памяти не затрагиваются.",
 "此操作无法撤销。记忆卡存档不受影响。"},
{"Import a memory card...", "Importar um memory card...", "メモリーカードを取り込む...", "Импортировать карту памяти...", "导入记忆卡..."},
{"Import a memory card", "Importar um memory card", "メモリーカードを取り込む", "Импорт карты памяти", "导入记忆卡"},
{"PS1 memory card", "Memory card de PS1", "PS1 メモリーカード", "Карта памяти PS1", "PS1 记忆卡"},
{"Replace which card? The current one is backed up first.", "Substituir qual cartão? O atual ganha um backup antes.",
 "どちらのカードと置き換えますか？ 現在のカードは先にバックアップされます。", "Какую карту заменить? Текущая сначала будет сохранена в резервную копию.",
 "替换哪张记忆卡？会先备份当前的记忆卡。"},
{"Imported into %s.", "Importado para %s.", "%s に取り込みました。", "Импортировано в %s.", "已导入到 %s。"},
{"Import failed.", "Falha ao importar.", "取り込みに失敗しました。", "Не удалось импортировать.", "导入失败。"},
{"Report a problem", "Relatar um problema", "問題を報告する", "Сообщить о проблеме", "报告问题"},
{"If the game crashes or misbehaves, create a report and attach it to an issue on GitHub. It holds the log of the last session, your settings and memory cards; never the game disc or BIOS.",
 "Se o jogo travar ou se comportar mal, crie um relatório e anexe a uma issue no GitHub. Ele traz o log da última partida, suas configurações e memory cards; nunca o disco do jogo nem a BIOS.",
 "ゲームが落ちたり、おかしな動作をしたりしたときは、レポートを作成して GitHub の Issue に添付してください。直前のプレイのログ、設定、メモリーカードが入ります。ゲームディスクや BIOS は含まれません。",
 "Если игра вылетает или ведёт себя странно, создайте отчёт и приложите его к issue на GitHub. В нём журнал последнего сеанса, ваши настройки и карты памяти; диска игры и BIOS там нет.",
 "如果游戏崩溃或运行异常，请创建报告并附加到 GitHub 的 Issue。报告包含上次游戏的日志、你的设置和记忆卡，绝不包含游戏光盘或 BIOS。"},
{"Create report", "Criar relatório", "レポートを作成", "Создать отчёт", "创建报告"},
{"Report saved to reports/%s", "Relatório salvo em reports/%s", "レポートを reports/%s に保存しました", "Отчёт сохранён в reports/%s", "报告已保存到 reports/%s"},
{"Open game log", "Abrir log do jogo", "ゲームのログを開く", "Открыть журнал игры", "打开游戏日志"},
{"No log yet. It is written the next time you play.", "Ainda não há log. Ele é gravado na próxima vez que você jogar.",
 "ログはまだありません。次にプレイしたときに書き込まれます。", "Журнала пока нет. Он появится при следующем запуске игры.",
 "还没有日志。下次游戏时会写入。"},
// ---- instalação
{"Disc image (.cue, .chd, .bin)", "Imagem de disco (.cue, .chd, .bin)", "ディスクイメージ (.cue, .chd, .bin)", "Образ диска (.cue, .chd, .bin)", "光盘镜像 (.cue, .chd, .bin)"},
{"Koudelka PC does not include the game. It is recompiled here, on your PC, from your disc.",
 "O Koudelka PC não traz o jogo. Ele é recompilado aqui, no seu PC, a partir do seu disco.",
 "Koudelka PC にゲームは含まれません。お手持ちのディスクから、この PC でリコンパイルします。",
 "Koudelka PC не содержит игру. Она перекомпилируется здесь, на вашем ПК, с вашего диска.",
 "Koudelka PC 不包含游戏本体。游戏会用你的光盘在这台电脑上重新编译。"},
{"Installation complete. Enjoy!", "Instalação concluída. Bom jogo!", "インストールが完了しました。お楽しみください！", "Установка завершена. Приятной игры!", "安装完成，祝你游戏愉快！"},
{"This folder is missing the installation files (setup folder).", "Esta pasta não tem os arquivos de instalação (pasta setup).",
 "このフォルダにはインストール用ファイル（setup フォルダ）がありません。", "В этой папке нет файлов установки (папки setup).", "此文件夹缺少安装文件（setup 文件夹）。"},
{"Prepare the discs", "Preparar os discos", "ディスクを準備", "Подготовка дисков", "准备光盘"},
{"Recompile the game", "Recompilar o jogo", "ゲームをリコンパイル", "Перекомпиляция игры", "重新编译游戏"},
{"Assemble the game folder", "Montar a pasta do jogo", "ゲームフォルダを構成", "Сборка папки игры", "组装游戏文件夹"},
{"[done]", "[feito]", "[完了]", "[готово]", "[完成]"},
{"[now]", "[agora]", "[実行中]", "[сейчас]", "[进行中]"},
{"Time: %s. Recompiling takes 5 to 15 minutes; you can leave it running.", "Tempo: %s. A recompilação leva de 5 a 15 minutos; pode deixar rodando.",
 "経過時間：%s。リコンパイルには 5〜15 分かかります。そのまま放置してかまいません。", "Время: %s. Перекомпиляция занимает от 5 до 15 минут; можно оставить её работать.",
 "用时：%s。重新编译需要 5 到 15 分钟，可以让它在后台运行。"},
{"Open the log", "Abrir o log", "ログを開く", "Открыть журнал", "打开日志"},
{"Choose the image of disc 1 of your Koudelka (US version, SLUS-01051) as .cue, .chd or .bin. Discs 2 to 4 are found automatically if they are in the same folder; otherwise, choose each one here. The launcher copies the discs to the disc folder, translates the game's code to C and compiles everything with the bundled compiler. Nothing is downloaded from the internet.",
 "Escolha a imagem do disco 1 do seu Koudelka (versão americana, SLUS-01051) em .cue, .chd ou .bin. Os discos 2 a 4 são encontrados automaticamente se estiverem na mesma pasta; se não, escolha cada um aqui. O launcher copia os discos para a pasta disc, traduz o código do jogo para C e compila tudo com o compilador incluso. Nada é baixado da internet.",
 "お手持ちの Koudelka（北米版、SLUS-01051）のディスク1のイメージ（.cue、.chd、.bin）を選んでください。ディスク2〜4は同じフォルダにあれば自動で見つかります。なければここで個別に選んでください。ランチャーはディスクを disc フォルダにコピーし、ゲームのコードを C に変換して、同梱のコンパイラですべてをコンパイルします。インターネットからは何もダウンロードしません。",
 "Выберите образ диска 1 вашей копии Koudelka (американская версия, SLUS-01051) в формате .cue, .chd или .bin. Диски 2–4 найдутся сами, если лежат в той же папке; иначе выберите каждый здесь. Лаунчер копирует диски в папку disc, переводит код игры на C и компилирует всё встроенным компилятором. Из интернета ничего не скачивается.",
 "请选择你的 Koudelka（美版，SLUS-01051）光盘 1 的镜像（.cue、.chd 或 .bin）。如果光盘 2 到 4 在同一文件夹中会被自动找到，否则请在这里逐一选择。启动器会把光盘复制到 disc 文件夹，将游戏代码转换为 C，并用附带的编译器完成编译。不会从网络下载任何内容。"},
{"Disc %d (required)", "Disco %d (obrigatório)", "ディスク %d（必須）", "Диск %d (обязательно)", "光盘 %d（必需）"},
{"(none)", "(nenhum)", "（なし）", "(нет)", "（无）"},
{"Browse...", "Procurar...", "参照...", "Обзор...", "浏览..."},
{"Clear", "Limpar", "クリア", "Убрать", "清除"},
{"Delete temporary build files at the end (frees space)", "Apagar os arquivos temporários da compilação no fim (libera espaço)",
 "最後にビルド用の一時ファイルを削除する（容量を空けます）", "Удалить временные файлы сборки в конце (освобождает место)", "完成后删除临时编译文件（释放空间）"},
{"Needs about 4 GB free during installation.", "São necessários cerca de 4 GB livres durante a instalação.",
 "インストール中は約 4 GB の空き容量が必要です。", "Во время установки нужно около 4 ГБ свободного места.", "安装期间需要约 4 GB 可用空间。"},
// mensagens do instalador (install.cpp)
{"Converting disc %d (CHD)...", "Convertendo o disco %d (CHD)...", "ディスク %d を変換中 (CHD)...", "Преобразование диска %d (CHD)...", "正在转换光盘 %d (CHD)..."},
{"Copying disc %d...", "Copiando o disco %d...", "ディスク %d をコピー中...", "Копирование диска %d...", "正在复制光盘 %d..."},
{"Installation canceled.", "Instalação cancelada.", "インストールを中止しました。", "Установка отменена.", "安装已取消。"},
{"This is not Koudelka (USA) disc %d (%s). Other regions are not supported.",
 "Este não é o disco %d do Koudelka (EUA) (%s). Outras regiões não são suportadas.",
 "これは Koudelka（北米版）のディスク %d（%s）ではありません。他の地域版には対応していません。",
 "Это не диск %d Koudelka (США) (%s). Другие регионы не поддерживаются.",
 "这不是 Koudelka（美版）光盘 %d（%s）。不支持其他地区版本。"},
{"Could not prepare disc %d. See the log.", "Não foi possível preparar o disco %d. Veja o log.",
 "ディスク %d を準備できませんでした。ログを確認してください。", "Не удалось подготовить диск %d. Смотрите журнал.", "无法准备光盘 %d，请查看日志。"},
{"Preparing the discs...", "Preparando os discos...", "ディスクを準備中...", "Подготовка дисков...", "正在准备光盘..."},
{"Reading the disc and translating the game's code to C...", "Lendo o disco e traduzindo o código do jogo para C...",
 "ディスクを読み込み、ゲームのコードを C に変換中...", "Чтение диска и перевод кода игры на C...", "正在读取光盘并将游戏代码转换为 C..."},
{"Compiling: %d of %d files", "Compilando: %d de %d arquivos", "コンパイル中：%d / %d ファイル", "Компиляция: %d из %d файлов", "正在编译：%d / %d 个文件"},
{"Translating the game's code to C...", "Traduzindo o código do jogo para C...", "ゲームのコードを C に変換中...", "Перевод кода игры на C...", "正在将游戏代码转换为 C..."},
{"Recompilation failed (code %d). See the log in setup\\install.log.", "A recompilação falhou (código %d). Veja o log em setup\\install.log.",
 "リコンパイルに失敗しました（コード %d）。setup\\install.log を確認してください。", "Перекомпиляция не удалась (код %d). Смотрите журнал setup\\install.log.",
 "重新编译失败（代码 %d）。请查看 setup\\install.log。"},
{"Assembling the game folder...", "Montando a pasta do jogo...", "ゲームフォルダを構成中...", "Сборка папки игры...", "正在组装游戏文件夹..."},
{"Could not copy KoudelkaPC.exe: %s", "Não foi possível copiar o KoudelkaPC.exe: %s", "KoudelkaPC.exe をコピーできませんでした：%s", "Не удалось скопировать KoudelkaPC.exe: %s", "无法复制 KoudelkaPC.exe：%s"},
{"Ready.", "Pronto.", "完了。", "Готово.", "完成。"},
};

std::atomic<int> g_lang{LANG_EN};

const std::unordered_map<std::string, const Row*>& index() {
    static const std::unordered_map<std::string, const Row*> m = [] {
        std::unordered_map<std::string, const Row*> r;
        for (const Row& row : kRows) r[row.en] = &row;
        return r;
    }();
    return m;
}

const char* pick(const Row& r, int lang) {
    const char* s = lang == LANG_PT ? r.pt : lang == LANG_JA ? r.ja : lang == LANG_RU ? r.ru : lang == LANG_ZH ? r.zh : r.en;
    return s && *s ? s : r.en;
}

const char* kCodes[LANG_COUNT] = {"en", "pt-BR", "ja", "ru", "zh-CN"};
const char* kNames[LANG_COUNT] = {"English", "Português (Brasil)", "日本語", "Русский", "简体中文"};

}  // namespace

void lang_set(int lang) { g_lang = (lang >= 0 && lang < LANG_COUNT) ? lang : LANG_EN; }
int lang_get() { return g_lang; }
const char* lang_code(int lang) { return kCodes[(lang >= 0 && lang < LANG_COUNT) ? lang : 0]; }
const char* lang_name(int lang) { return kNames[(lang >= 0 && lang < LANG_COUNT) ? lang : 0]; }

int lang_from_code(const std::string& code) {
    for (int i = 0; i < LANG_COUNT; ++i)
        if (code == kCodes[i]) return i;
    if (code.rfind("pt", 0) == 0) return LANG_PT;
    if (code.rfind("zh", 0) == 0) return LANG_ZH;
    return LANG_EN;
}

std::vector<std::string> lang_all_text(int lang) {
    std::vector<std::string> out;
    for (const Row& r : kRows) out.push_back(pick(r, lang));
    for (const char* n : kNames) out.push_back(n);
    return out;
}

const char* T(const char* en) {
    int lang = g_lang;
    if (lang == LANG_EN) return en;
    auto it = index().find(en);
    return it == index().end() ? en : pick(*it->second, lang);
}

std::string TF(const char* en, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, en);
    vsnprintf(buf, sizeof buf, T(en), ap);
    va_end(ap);
    return buf;
}
