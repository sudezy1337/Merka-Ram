#include "Window.h"
#include "History.h"
#include "system/Integration.h"
#include <QtWidgets>
#include <QtConcurrent/QtConcurrentRun>
#include <windows.h>
#include <cmath>

class Gauge final : public QWidget {
public:
    explicit Gauge(QWidget *parent = nullptr) : QWidget(parent) {
        setMinimumSize(142,142);
    }
    void setUsage(int value) { usage = value; update(); }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal size = qMin(width(),height())-22;
        const QRectF ring((width()-size)/2,(height()-size)/2,size,size);
        auto track = palette().color(QPalette::WindowText);
        track.setAlpha(44);
        p.setPen(QPen(track,11));
        p.drawEllipse(ring);
        if (usage > 0) {
            p.setPen(QPen(palette().color(QPalette::Highlight),11,Qt::SolidLine,Qt::RoundCap));
            p.drawArc(ring,90*16,-usage*360*16/100);
        }
    }
private:
    int usage = 0;
};

namespace {
QLabel *label(const QString &text = {}) {
    auto w = new QLabel(text);
    w->setWordWrap(true);
    w->setTextFormat(Qt::PlainText);
    w->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return w;
}
QScrollArea *scrollPage(QWidget *page) {
    auto area = new QScrollArea;
    area->setFrameShape(QFrame::NoFrame);
    area->setWidgetResizable(true);
    area->setWidget(page);
    return area;
}
QGroupBox *card(const QString &title, QLabel *&value) {
    auto box = new QGroupBox(title);
    auto layout = new QVBoxLayout(box);
    value = label("—");
    layout->addWidget(value);
    return box;
}
double luminance(QColor c) {
    auto linear = [](double x){ return x <= .04045 ? x/12.92 : std::pow((x+.055)/1.055,2.4); };
    return .2126*linear(c.redF())+.7152*linear(c.greenF())+.0722*linear(c.blueF());
}
}
QString Window::t(const char *ru, const char *en) const { return QString::fromUtf8(english ? en : ru); }

Window::Window(Settings settings) : cfg(settings), english(cfg.language == "en") {
    session.start();
    setWindowTitle(t("Мерка · монитор памяти","Merka · memory monitor"));
    auto tabs = new QTabWidget;
    tabs->addTab(scrollPage(dashboard()), t("&Обзор","&Overview"));
    tabs->addTab(scrollPage(visuals()), t("О&формление","&Visuals"));
    tabs->addTab(scrollPage(preferences()), t("&Настройки","&Settings"));
    tabs->addTab(scrollPage(about()), t("О &программе","&About"));
    setCentralWidget(tabs);
    resize(850,760);
    theme();

    auto menu = new QMenu(this);
    menu->addAction(t("Открыть окно","Open window"),this,&Window::openWindow);
    menu->addAction(t("Очистить память Мерки","Trim Merka memory"),this,[this]{requestTrim(false);});
    autoAction = menu->addAction(t("Автоматическая очистка","Automatic trim"));
    autoAction->setCheckable(true);
    autoAction->setChecked(cfg.automatic);
    connect(autoAction,&QAction::toggled,autoCheck,&QCheckBox::setChecked);
    menu->addSeparator();
    menu->addAction(t("Выход","Quit"),qApp,&QApplication::quit);
    tray.setContextMenu(menu);
    tray.setIcon(windowIcon());
    tray.setToolTip(windowTitle());
    connect(&tray,&QSystemTrayIcon::activated,this,[this](auto reason){
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) openWindow();
    });
    tray.show();
    connect(&reader,&QFutureWatcher<Snapshot>::finished,this,[this]{
        busy = false;
        auto s = reader.result();
        showSample(s);
        if (cfg.automatic && s.ram && s.ram->load >= cfg.threshold &&
            session.elapsed() >= cfg.cooldown * 60000LL &&
            (!attempted || sinceAttempt.elapsed() >= cfg.cooldown * 60000LL))
            requestTrim(true);
    });
    connect(&cleaner,&QFutureWatcher<TrimResult>::finished,this,&Window::finishTrim);
    connect(&timer,&QTimer::timeout,this,&Window::poll);
    timer.start(cfg.interval*1000);
    initialError = Integration::setShortcut(winId(),cfg.shortcut);
    updatePolicy();
    poll();
}
Window::~Window() {
    timer.stop();
    Integration::setShortcut(winId(),0);
    reader.waitForFinished();
    cleaner.waitForFinished();
}
QWidget *Window::dashboard() {
    auto page = new QWidget;
    auto layout = new QVBoxLayout(page);
    layout->setContentsMargins(20,12,20,16);
    auto summary = new QFrame;
    summary->setObjectName("surface");
    auto hero = new QHBoxLayout(summary);
    hero->setContentsMargins(14,12,18,12);
    hero->setSpacing(18);
    gauge = new Gauge;
    gauge->setMaximumWidth(185);
    auto gaugeLayout = new QVBoxLayout(gauge);
    load = label("—"); load->setObjectName("load"); load->setAlignment(Qt::AlignCenter);
    load->setAccessibleName(t("Загрузка RAM","RAM usage"));
    gaugeLayout->addWidget(load);
    hero->addWidget(gauge);
    auto detail = new QVBoxLayout;
    auto title = label(t("Оперативная память","Physical memory"));
    title->setObjectName("heading");
    detail->addWidget(title);
    auto metrics = new QGridLayout;
    auto metric = [&](int row,int column,QString name,QLabel *&value) {
        auto block = new QVBoxLayout;
        auto caption = label(name);
        caption->setObjectName("caption");
        block->addWidget(caption);
        value = label("—"); value->setObjectName("metric");
        value->setAccessibleName(name);
        block->addWidget(value);
        metrics->addLayout(block,row,column);
    };
    metric(0,0,t("Занято","Used"),used);
    metric(0,1,t("Доступно","Available"),available);
    metric(1,0,t("Всего","Total"),total);
    metric(1,1,t("Свободно","Free"),freePages);
    detail->addLayout(metrics);
    hero->addLayout(detail,1);
    layout->addWidget(summary);

    auto chart = new QFrame;
    chart->setObjectName("surface");
    auto stack = new QVBoxLayout(chart);
    auto chartTop = new QHBoxLayout;
    auto chartTitle = label(t("История загрузки","Usage history"));
    chartTitle->setObjectName("heading");
    chartTop->addWidget(chartTitle,1);
    auto periods = new QComboBox;
    for (int n : {1,5,15,60}) periods->addItem(QString::number(n)+t(" мин"," min"),n);
    periods->setCurrentIndex(periods->findData(cfg.period));
    periods->setAccessibleName(t("Период графика","History period"));
    chartTop->addWidget(periods);
    stack->addLayout(chartTop);
    history = new History;
    history->setAccessibleName(chartTitle->text()); history->setPeriod(cfg.period);
    stack->addWidget(history);
    connect(periods,&QComboBox::currentIndexChanged,this,[this,periods]{
        cfg.period = periods->currentData().toInt(); history->setPeriod(cfg.period); persist();
    });
    layout->addWidget(chart,1);
    auto row = new QHBoxLayout;
    row->addWidget(card(t("Выделено / предел","Commit / limit"),commit),2);
    row->addWidget(card(t("Процессы","Processes"),processes),1);
    layout->addLayout(row);
    layout->addWidget(card(t("Авторежим","Automatic trim"),policy));
    clean = new QPushButton(t("Очистить рабочий набор Мерки","Trim Merka’s working set"));
    clean->setObjectName("primary");
    connect(clean,&QPushButton::clicked,this,[this]{requestTrim(false);});
    layout->addWidget(clean);
    result = label(t("Очищается только память самой Мерки. При следующем обращении страницы могут загрузиться снова.",
                     "Only Merka’s resident pages are trimmed. Accessing them again can bring them back into RAM."));
    layout->addWidget(result);
    errors = label(); layout->addWidget(errors);
    layout->addStretch();
    return page;
}
QWidget *Window::preferences() {
    auto page = new QWidget;
    auto layout = new QVBoxLayout(page);
    auto group = [&](QString title) {
        auto box = new QGroupBox(title);
        layout->addWidget(box);
        auto form = new QFormLayout(box);
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);
        return form;
    };
    auto spin = [&](QFormLayout *form, QString title, int &setting, int lo, int hi, auto applied) {
        auto field = new QSpinBox; field->setRange(lo,hi); field->setValue(setting);
        field->setKeyboardTracking(false);
        form->addRow(title,field);
        connect(field,&QSpinBox::valueChanged,this,[this,&setting,applied](int value){
            setting = value; applied(); persist();
        });
    };
    auto check = [&](QFormLayout *form, QString title, bool &setting, auto applied) {
        auto field = new QCheckBox(title); field->setChecked(setting); form->addRow(field);
        connect(field,&QCheckBox::toggled,this,[this,&setting,applied](bool value){
            setting = value; applied(); persist();
        });
        return field;
    };
    auto monitoring = group(t("Мониторинг и очистка","Monitoring and trim"));
    spin(monitoring,t("Обновление, с","Sample interval, s"),cfg.interval,1,60,[this]{timer.setInterval(cfg.interval*1000);});
    autoCheck = check(monitoring,t("Очищать рабочий набор Мерки по порогу","Trim Merka at the usage threshold"),
                      cfg.automatic,[this]{autoAction->setChecked(cfg.automatic); updatePolicy();});
    spin(monitoring,t("Порог RAM, %","RAM threshold, %"),cfg.threshold,50,99,[this]{updatePolicy();});
    spin(monitoring,t("Пауза, мин","Cooldown, min"),cfg.cooldown,5,1440,[this]{updatePolicy();});
    check(monitoring,t("Показывать уведомления в трее","Show tray notifications"),cfg.notify,[]{});
    monitoring->addRow(label(t("В фоне автоочистка выполняется только при включённых уведомлениях и доступном трее.",
        "Background automatic trim requires notifications and an available system tray.")));

    auto system = group(t("Интеграция с Windows","Windows integration"));
    check(system,t("Сворачивать в трей","Minimize to tray"),cfg.toTray,[]{});
    auto startup = new QCheckBox(t("Запускать при входе в Windows","Launch at Windows sign-in"));
    QString error;
    startup->setChecked(Integration::startupEnabled(error));
    if (!error.isEmpty()) { startup->setEnabled(false); system->addRow(label(error)); }
    system->addRow(startup);
    connect(startup,&QCheckBox::toggled,this,[this,startup](bool enabled){
        auto error = Integration::setStartup(enabled);
        if (!error.isEmpty()) {
            QSignalBlocker block(startup); startup->setChecked(!enabled);
            QMessageBox::warning(this,windowTitle(),error);
        }
    });
    auto keys = new QComboBox;
    keys->addItems({t("Отключена","Disabled"),"Ctrl+Alt+M","Ctrl+Alt+R"});
    keys->setCurrentIndex(cfg.shortcut); system->addRow(t("Вызов окна","Show window shortcut"),keys);
    connect(keys,&QComboBox::currentIndexChanged,this,[this,keys](int choice){
        auto error = Integration::setShortcut(winId(),choice);
        if (!error.isEmpty()) {
            QSignalBlocker block(keys); keys->setCurrentIndex(0); choice = 0;
            QMessageBox::warning(this,windowTitle(),t("Не удалось назначить сочетание. ","Shortcut registration failed. ")+error);
        }
        cfg.shortcut = choice; persist();
    });
    auto lang = new QComboBox; lang->addItems({"Русский","English"});
    lang->setCurrentIndex(english ? 1 : 0);
    system->addRow(t("Язык после перезапуска","Language after restart"),lang);
    connect(lang,&QComboBox::currentIndexChanged,this,[this](int n){cfg.language = n ? "en" : "ru"; persist();});
    layout->addStretch(); return page;
}
 
QWidget *Window::visuals() {
    auto page = new QWidget;
    auto layout = new QVBoxLayout(page);
    layout->setContentsMargins(20,12,20,16);
    auto controls = new QGroupBox(t("Внешний вид","Appearance"));
    auto form = new QFormLayout(controls);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    auto mode = new QComboBox;
    mode->setObjectName("themeChoice");
    mode->addItems({t("Светлая","Light"),t("Тёмная","Dark")});
    auto density = new QComboBox;
    density->setObjectName("densityChoice");
    density->addItems({t("Обычная","Comfortable"),t("Компактная","Compact")});
    auto size = new QSpinBox;
    size->setObjectName("textSize");
    size->setRange(9,16);
    size->setSuffix(t(" пт"," pt"));
    size->setKeyboardTracking(false);
    form->addRow(t("&Тема","&Theme"),mode);
    form->addRow(t("&Плотность","&Density"),density);
    form->addRow(t("&Размер текста","Text si&ze"),size);
    layout->addWidget(controls);

    auto colors = new QGroupBox(t("Акцентный цвет","Accent color"));
    auto colorLayout = new QVBoxLayout(colors);
    auto swatches = new QGridLayout;
    auto group = new QButtonGroup(colors);
    const QList<QPair<QString,QString>> choices{
        {t("Мята","Mint"),"#68dab3"}, {t("Небо","Sky"),"#79b6ff"},
        {t("Ирис","Iris"),"#b49afa"}, {t("Янтарь","Amber"),"#fac574"},
        {t("Коралл","Coral"),"#ff9b9b"}, {t("Бирюза","Teal"),"#6bd5e0"}
    };
    for (qsizetype i=0; i<choices.size(); ++i) {
        const auto choice = choices.at(i);
        auto button = new QRadioButton(choice.first);
        button->setObjectName(choice.second);
        QPixmap chip(16,16);
        chip.fill(QColor(choice.second));
        button->setIcon(QIcon(chip));
        group->addButton(button);
        swatches->addWidget(button,int(i/2),int(i%2));
        connect(button,&QRadioButton::clicked,this,[this,choice]{cfg.accent = choice.second; theme(); persist();});
    }
    colorLayout->addLayout(swatches);
    auto custom = new QPushButton;
    auto apply = [=,this]{
        const QSignalBlocker m(mode), d(density), s(size);
        mode->setCurrentIndex(cfg.dark);
        density->setCurrentIndex(cfg.compact);
        size->setValue(cfg.font);
        group->setExclusive(false);
        for (auto button : group->buttons()) button->setChecked(button->objectName()==cfg.accent);
        group->setExclusive(true);
        custom->setText(t("Свой цвет · ","Custom color · ")+cfg.accent.toUpper());
    };
    colorLayout->addWidget(custom,0,Qt::AlignLeft);
    layout->addWidget(colors);
    for (auto button : group->buttons()) connect(button,&QAbstractButton::clicked,this,apply);
    connect(custom,&QPushButton::clicked,this,[this,apply]{
        const auto selected = QColorDialog::getColor(QColor(cfg.accent),this,t("Акцентный цвет","Accent color"));
        if (selected.isValid()) { cfg.accent = selected.name(); apply(); theme(); persist(); }
    });
    connect(mode,&QComboBox::currentIndexChanged,this,[this](int value){cfg.dark = value==1; theme(); persist();});
    connect(density,&QComboBox::currentIndexChanged,this,[this](int value){cfg.compact = value==1; theme(); persist();});
    connect(size,&QSpinBox::valueChanged,this,[this](int value){cfg.font = value; theme(); persist();});

    auto preview = new QGroupBox(t("Предпросмотр","Preview"));
    auto row = new QHBoxLayout(preview);
    auto sample = new Gauge;
    sample->setMaximumWidth(185);
    sample->setUsage(62);
    auto center = new QVBoxLayout(sample);
    auto example = label("62%");
    example->setAlignment(Qt::AlignCenter);
    example->setObjectName("previewLoad");
    center->addWidget(example);
    row->addWidget(sample);
    auto exampleText = label(t("Загрузка RAM","RAM usage"));
    exampleText->setObjectName("heading");
    row->addWidget(exampleText,1);
    layout->addWidget(preview);
    layout->addStretch();
    auto reset = new QPushButton(t("Сбросить оформление","Reset appearance"));
    reset->setObjectName("resetVisuals");
    layout->addWidget(reset,0,Qt::AlignLeft);
    connect(reset,&QPushButton::clicked,this,[this,apply]{
        const Settings defaults;
        cfg.dark = defaults.dark;
        cfg.compact = defaults.compact;
        cfg.font = defaults.font;
        cfg.accent = defaults.accent;
        apply(); theme(); persist();
    });
    apply();
    return page;
}

void Window::theme() {
    QColor background(cfg.dark ? "#10191f" : "#eef2f1");
    QColor surface(cfg.dark ? "#1b2932" : "#ffffff");
    QColor ink(cfg.dark ? "#f0f6f4" : "#162c32");
    QColor accent(cfg.accent);
    // Keep the chart and keyboard focus visible even for low-contrast selections.
    QColor stroke = accent;
    auto contrast = [&](QColor a,QColor b){
        double x = luminance(a), y = luminance(b);
        return (std::max(x,y)+.05)/(std::min(x,y)+.05);
    };
    for (int i=0; i<12 && contrast(stroke,surface)<3; ++i)
        stroke = QColor::fromRgbF((stroke.redF()+ink.redF())/2,
                                  (stroke.greenF()+ink.greenF())/2,(stroke.blueF()+ink.blueF())/2);
    QPalette p;
    p.setColor(QPalette::Window,background); p.setColor(QPalette::WindowText,ink);
    p.setColor(QPalette::Base,surface); p.setColor(QPalette::Text,ink);
    p.setColor(QPalette::Button,surface); p.setColor(QPalette::ButtonText,ink);
    p.setColor(QPalette::Highlight,stroke);
    p.setColor(QPalette::HighlightedText,luminance(stroke)>.179 ? Qt::black : Qt::white);
    qApp->setPalette(p);
    qApp->setFont(QFont("Segoe UI",cfg.font));
    setStyleSheet(QString(R"(
        QTabWidget::pane {border:0; border-top:1px solid %2;}
        QTabBar::tab {padding:%5px 13px; border-bottom:3px solid transparent;}
        QTabBar::tab:selected {border-bottom-color:%8; font-weight:600;}
        QFrame#surface, QGroupBox {background:%1; border:1px solid %2; border-radius:12px; padding:%3px;}
        QGroupBox {margin-top:0.8em;}
        QGroupBox::title {subcontrol-origin:margin; left:12px; padding:0 4px;}
        QLabel#load, QLabel#previewLoad, QLabel#brand {font-size:%4pt; font-weight:700;}
        QLabel#heading, QLabel#metric {font-size:%9pt; font-weight:600;}
        QLabel#caption {color:%10;}
        QPushButton, QComboBox, QSpinBox {padding:%5px;}
        QPushButton#primary {background:%6; color:%7; border:2px solid transparent; border-radius:8px; font-weight:600; min-height:24px;}
        QPushButton#primary:focus {border-color:%7;}
        QPushButton#primary:disabled {background:%2; color:%10;}
    )").arg(surface.name(),cfg.dark ? "#3d515d" : "#c0cfcb").arg(cfg.compact?4:9)
       .arg(cfg.font+22).arg(cfg.compact?4:8).arg(accent.name(),
           luminance(accent)>.179?"#000000":"#ffffff",stroke.name()).arg(cfg.font+3)
       .arg(cfg.dark ? "#c0d0d5" : "#456068"));
    history->setMinimumHeight(cfg.compact ? 132 : 174);
}
void Window::persist() {
    auto err = cfg.save();
    if (!err.isEmpty()) QMessageBox::warning(this,windowTitle(),
        t("Не удалось сохранить настройки. ","Could not save settings. ")+err);
}
void Window::poll() {
    if (busy) return;
    busy = true;
    reader.setFuture(QtConcurrent::run(measure));
}
QString Window::format(quint64 bytes,bool mib) const {
    double unit = mib ? 1048576.0 : 1073741824.0;
    return QLocale(english ? QLocale::English : QLocale::Russian).toString(bytes/unit,'f',2)
        + (mib ? t(" МиБ"," MiB") : t(" ГиБ"," GiB"));
}
void Window::showSample(const Snapshot &s) {
    QString percent = s.ram ? QString::number(s.ram->load)+"%" : "—";
    load->setText(percent);
    gauge->setUsage(s.ram ? s.ram->load : 0);
    used->setText(s.ram ? format(s.ram->total-s.ram->available) : "—");
    available->setText(s.ram ? format(s.ram->available) : "—");
    total->setText(s.ram ? format(s.ram->total) : "—");
    freePages->setText(s.freePagesBytes ? format(*s.freePagesBytes) : "—");
    commit->setText(s.counters ? format(s.counters->committed)+" / "+format(s.counters->limit) : "—");
    processes->setText(s.counters ? QString::number(s.counters->processes) : "—");
    errors->setText(s.errors.join("\n")); errors->setVisible(!s.errors.isEmpty());
    history->record(s.ram ? s.ram->load : -1,cfg.interval);
    history->setAccessibleDescription(percent);
    tray.setToolTip("Merka · RAM "+percent);
    QPixmap pm(64,64); pm.fill(Qt::transparent);
    QPainter painter(&pm); painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(QColor(cfg.accent)); painter.setPen(Qt::NoPen);
    painter.drawRoundedRect(pm.rect(),12,12);
    painter.setPen(luminance(QColor(cfg.accent))>.179?Qt::black:Qt::white);
    auto font = painter.font(); font.setBold(true); font.setPixelSize(32); painter.setFont(font);
    painter.drawText(pm.rect(),Qt::AlignCenter,s.ram ? QString::number(s.ram->load) : "—");
    painter.end(); tray.setIcon(QIcon(pm));
}
void Window::updatePolicy() {
    policy->setText(cfg.automatic
        ? t("Включён   ·   от %1% RAM   ·   пауза %2 мин","Enabled   ·   from %1% RAM   ·   %2 min cooldown")
          .arg(cfg.threshold).arg(cfg.cooldown)
        : t("Выключен · доступна ручная очистка","Off · manual trim available"));
}
void Window::notify(const QString &message) {
    if (cfg.notify && QSystemTrayIcon::isSystemTrayAvailable() && QSystemTrayIcon::supportsMessages())
        tray.showMessage(windowTitle(),message,QSystemTrayIcon::Information,5000);
}
void Window::requestTrim(bool automatic) {
    const bool background = !isVisible() || isMinimized();
    if (automatic && background && (!cfg.notify || !QSystemTrayIcon::isSystemTrayAvailable()
            || !QSystemTrayIcon::supportsMessages())) return;
    if (!automatic && background) openWindow();
    if (busy || (attempted && sinceAttempt.elapsed()<30000)) {
        if (!automatic) statusBar()->showMessage(busy ? t("Идёт измерение. Повторите через секунду.","Measurement in progress. Try again in a second.")
            : t("Между очистками должно пройти 30 секунд.","Allow 30 seconds between trims."),5000);
        return;
    }
    busy = true; attempted = true; sinceAttempt.start();
    clean->setEnabled(false);
    QString msg = automatic ? t("Автоочистка рабочего набора Мерки…","Automatically trimming Merka’s working set…")
                            : t("Очистка рабочего набора Мерки…","Trimming Merka’s working set…");
    result->setText(msg); if (automatic) notify(msg);
    cleaner.setFuture(QtConcurrent::run(trimSelf));
}
void Window::finishTrim() {
    auto r = cleaner.result(); busy = false; clean->setEnabled(true);
    showSample(r.after);
    auto change = [&](std::optional<quint64> a,std::optional<quint64> b){
        QString text = (a?format(*a,true):"—")+" → "+(b?format(*b,true):"—");
        if (a && b) text += "   (Δ "+QString(*b>=*a ? "+" : "−")+format(*b>=*a ? *b-*a : *a-*b,true)+")";
        return text;
    };
    QString heading = r.error.isEmpty() ? t("Запрос выполнен","Trim request completed")
                                        : t("Windows отклонила запрос · ","Windows rejected the request · ")+r.error;
    auto available = [](const Snapshot &s)->std::optional<quint64>{
        if (s.ram) return s.ram->available;
        return {};
    };
    QString report = QTime::currentTime().toString("HH:mm:ss")+"   "+heading+"\n"
        +t("Рабочий набор Мерки: ","Merka working set: ")+change(r.before.workingSet,r.after.workingSet)+"\n"
        +t("Доступно во всей системе: ","System available: ")+change(available(r.before),available(r.after));
    if (r.before.workingSet && r.after.workingSet && *r.after.workingSet >= *r.before.workingSet)
        report += t("\nСокращения не измерено. Страницы могли остаться в RAM или вернуться к моменту замера.",
                    "\nNo decrease measured. Pages may have stayed resident or returned before sampling.");
    QStringList problems = r.before.errors + r.after.errors;
    problems.removeDuplicates();
    if (!problems.isEmpty()) report += "\n"+problems.join("\n");
    result->setText(report); notify(report);
}
void Window::openWindow() { showNormal(); raise(); activateWindow(); }
void Window::changeEvent(QEvent *event) {
    QMainWindow::changeEvent(event);
    if (event->type()==QEvent::WindowStateChange && isMinimized() && cfg.toTray &&
        QSystemTrayIcon::isSystemTrayAvailable())
        QTimer::singleShot(0,this,[this]{if (isMinimized() && QSystemTrayIcon::isSystemTrayAvailable()) hide();});
}
bool Window::nativeEvent(const QByteArray &type,void *message,qintptr *resultCode) {
    auto msg = static_cast<MSG*>(message);
    if (msg->message == WM_HOTKEY && msg->wParam == Integration::shortcutId) {
        openWindow(); *resultCode = 0; return true;
    }
    return QMainWindow::nativeEvent(type,message,resultCode);
}
QWidget *Window::about() {
    auto page = new QWidget; auto layout = new QVBoxLayout(page);
    auto name = label(t("Мерка","Merka")); name->setObjectName("brand");
    layout->addWidget(name);
    layout->addWidget(label(t("Версия 1.0 · монитор оперативной памяти Windows",
                              "Version 1.0 · Windows physical memory monitor")));
    layout->addWidget(label(t("Доступная RAM включает страницы, которые Windows может сразу использовать повторно. Выделенная память (commit) учитывает обязательства системы по предоставлению памяти процессам.",
        "Available RAM includes pages Windows can reuse immediately. Commit measures the system’s commitments to provide memory to processes.")));
    layout->addWidget(label(t("EmptyWorkingSet просит Windows удалить доступные для вытеснения страницы из рабочего набора Мерки. Повторный доступ может потребовать чтения с диска. Изменение RAM всей системы зависит также от других программ.",
        "EmptyWorkingSet asks Windows to evict eligible pages from Merka’s working set. Later access may require disk reads. Other programs also affect system-wide available RAM.")));
    layout->addWidget(label(t("Права администратора не требуются. Политики Windows могут ограничивать автозапуск, горячие клавиши и доставку уведомлений.",
        "Administrator rights are unnecessary. Windows policies can restrict startup, shortcuts and notification delivery.")));
    layout->addStretch(); return page;
}
