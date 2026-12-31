// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "MillDialog.h"

#include "BoardText.h"
#include "Language.h"
#include "MillView.h"
#include "ScreenFit.h"

#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollArea>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <map>

namespace simc::ui {

using namespace pcb;

namespace {

QString inMm(double mm) { return BoardWords::millimetres(mm * 1000); }

// Letters that any machine and any memory card take.
QString plain(const QString& text) {
    QString out;
    for (QChar c : text.normalized(QString::NormalizationForm_D))
        if (c.unicode() < 128 && (c.isLetterOrNumber() || c == '-' || c == '_' || c == '.')) out += c;
        else if (c == ' ') out += '-';
    return out;
}

} // namespace

MillDialog::MillDialog(const Board& board, const QString& name, QWidget* parent) : QDialog(parent), board_(board), name_(name) {
    setWindowTitle(tr("Fresar a placa numa CNC (G-code)"));
    auto* columns = new QHBoxLayout(this);

    auto* inside = new QWidget;
    auto* left = new QVBoxLayout(inside);
    left->setContentsMargins(0, 0, 8, 0);
    QFormLayout* form = nullptr;
    const auto section = [&](const QString& title) {
        auto* t = new QLabel(title);
        t->setObjectName("sectionTitle");
        t->setWordWrap(true);
        left->addWidget(t);
        form = new QFormLayout;
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        left->addLayout(form);
    };
    timer_ = new QTimer(this);
    timer_->setSingleShot(true);
    timer_->setInterval(200);
    connect(timer_, &QTimer::timeout, this, &MillDialog::refresh);
    const auto changed = [this] {
        if (!filling_) timer_->start();
    };
    const auto box = [&](const char* object, const QString& title, const QString& help, double least, double most, int decimals, const QString& unit) {
        auto* b = new QDoubleSpinBox;
        b->setObjectName(QLatin1String(object));
        b->setDecimals(decimals);
        b->setRange(least, most);
        b->setSuffix(unit);
        b->setButtonSymbols(QAbstractSpinBox::NoButtons);
        b->setKeyboardTracking(false);
        b->setToolTip(help);
        auto* l = new QLabel(title);
        l->setToolTip(help);
        form->addRow(l, b);
        connect(b, &QDoubleSpinBox::valueChanged, this, changed);
        return b;
    };
    const QString mm = QStringLiteral(" mm"), speed = tr(" mm/min");

    section(tr("Máquina"));
    controller_ = new QComboBox;
    for (const auto& c : millControllers()) controller_->addItem(QString::fromStdString(c.name), QString::fromStdString(c.id));
    controller_->setToolTip(tr("O controle da máquina. GRBL é o das CNC pequenas, como a 3018."));
    form->addRow(tr("Controle"), controller_);
    spindle_ = box("millSpindle", tr("Rotação"), tr("Rotação da fresa. Use a que a sua máquina alcança."), 100, 60000, 0, tr(" rpm"));
    travel_ = box("millTravel", tr("Altura para andar"), tr("Quanto a fresa sobe para ir de um lugar a outro. Tem de passar por cima dos parafusos e grampos."), 0.5, 50, 1, mm);
    thickness_ = box("millThickness", tr("Espessura da placa"), tr("A comum é 1,6 mm."), 0.2, 10, 2, mm);

    section(tr("1. Isolar: contornar as trilhas"));
    toolForm_ = form;
    toolType_ = new QComboBox;
    toolType_->setObjectName("millToolType");
    toolType_->addItems({tr("Fresa V (ponta fina)"), tr("Fresa reta")});
    connect(toolType_, &QComboBox::currentIndexChanged, this, changed);
    form->addRow(tr("Fresa"), toolType_);
    tip_ = box("millTip", tr("Largura da ponta"), tr("Vem escrita na fresa, por exemplo 0,1 mm."), 0.01, 3, 2, mm);
    angle_ = box("millAngle", tr("Ângulo"), tr("Ângulo inteiro da ponta. Os comuns são 20°, 30° e 60°."), 1, 150, 0, QStringLiteral("°"));
    flat_ = box("millFlat", tr("Diâmetro"), {}, 0.05, 6, 2, mm);
    depth_ = box("millDepth", tr("Profundidade"), tr("O cobre comum tem 0,035 mm. Um pouco mais compensa a placa torta, mas a fresa V corta mais largo."), 0.02, 1, 2, mm);
    passes_ = box("millPasses", tr("Voltas"), tr("Cada volta deixa o espaço em volta da trilha mais largo, e fica mais fácil soldar."), 1, 20, 0, {});
    isolateFeed_ = box("millIsolateFeed", tr("Avanço"), tr("Velocidade cortando para os lados"), 1, 5000, 0, speed);
    plungeFeed_ = box("millPlungeFeed", tr("Descida"), tr("Velocidade entrando na placa"), 1, 2000, 0, speed);
    width_ = new QLabel;
    width_->setObjectName("help");
    width_->setWordWrap(true);
    left->addWidget(width_);

    section(tr("2. Furar"));
    bits_ = new QLineEdit;
    bits_->setObjectName("millBits");
    bits_->setPlaceholderText(tr("ex.: 0,8; 1; 1,2"));
    bits_->setToolTip(tr("Separe com ponto e vírgula. O app escolhe a mais próxima para cada furo.\nVazio: ele diz quais brocas usar."));
    connect(bits_, &QLineEdit::textChanged, this, changed);
    form->addRow(tr("Brocas que você tem"), bits_);
    drillFeed_ = box("millDrillFeed", tr("Descida"), tr("Velocidade entrando na placa"), 1, 2000, 0, speed);

    section(tr("3. Cortar o contorno"));
    cutter_ = box("millCutter", tr("Fresa reta"), tr("Diâmetro. Ela também abre os furos maiores que ela."), 0.3, 6, 2, mm);
    stepDown_ = box("millStep", tr("Desce por volta"), tr("Fresa fina quebra se cortar fundo de uma vez."), 0.05, 3, 2, mm);
    cutFeed_ = box("millCutFeed", tr("Avanço"), tr("Velocidade cortando para os lados"), 1, 5000, 0, speed);
    tabs_ = box("millTabs", tr("Pontes"), tr("Pedaços que ficam sem cortar, para a placa não se soltar no fim. Depois você corta com alicate."), 0, 40, 0, {});
    tabWidth_ = box("millTabWidth", tr("Largura da ponte"), {}, 0.5, 30, 1, mm);
    left->addStretch(1);

    auto* scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setWidget(inside);
    // Wide enough for the fields next to a scroll bar.
    scroll->setFixedWidth(std::max(330, inside->minimumSizeHint().width() + 24));
    columns->addWidget(scroll);

    auto* right = new QVBoxLayout;
    columns->addLayout(right, 1);
    view_ = new MillView;
    view_->setToolTip(tr("Roda do mouse aproxima, arrastar move, dois cliques mostram tudo"));
    right->addWidget(view_, 1);
    auto* title = new QLabel(tr("Um arquivo para cada fresa ou broca, nesta ordem. Clique para ver o caminho:"));
    title->setObjectName("help");
    title->setWordWrap(true);
    right->addWidget(title);
    steps_ = new QListWidget;
    steps_->setObjectName("millSteps");
    steps_->setMaximumHeight(130);
    connect(steps_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row >= 0) view_->setJob(row);
    });
    right->addWidget(steps_);
    problems_ = new QLabel;
    problems_->setObjectName("millProblems");
    problems_->setWordWrap(true);
    connect(problems_, &QLabel::linkActivated, this, [this](const QString& link) {
        const auto i = std::size_t(link.toInt());
        if (i >= plan_.tight.size()) return;
        view_->showSpot(plan_.tight[i].side, plan_.tight[i].at);
        const QSignalBlocker still(steps_);
        steps_->setCurrentRow(view_->job());
    });
    right->addWidget(problems_);
    auto* row = new QHBoxLayout;
    row->addStretch(1);
    auto* close = new QPushButton(tr("Fechar"));
    close->setAutoDefault(false);
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    row->addWidget(close);
    auto* write = new QPushButton(tr("Salvar os arquivos…"));
    write->setObjectName("millSave");
    write->setAutoDefault(false);
    connect(write, &QPushButton::clicked, this, [this] {
        refresh();
        const QString folder = QFileDialog::getExistingDirectory(this, tr("Onde salvar os arquivos da fresa"),
                                                                 QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
        if (folder.isEmpty()) return;
        QString error;
        if (save(folder, &error).isEmpty()) QMessageBox::warning(this, tr("Não foi possível exportar"), error);
        else accept();
    });
    row->addWidget(write);
    right->addLayout(row);

    MillSettings s;
    QSettings kept = appSettings();
    kept.beginGroup(QStringLiteral("fresa"));
    const auto load = [&](const char* key, double& to) { to = kept.value(QLatin1String(key), to).toDouble(); };
    s.vBit = kept.value("v", s.vBit).toBool();
    for (auto [key, to] : std::initializer_list<std::pair<const char*, double*>>{
             {"ponta", &s.tip}, {"angulo", &s.angle}, {"reta", &s.flat}, {"profundidade", &s.depth}, {"avanco", &s.isolateFeed}, {"descida", &s.plungeFeed},
             {"descida_broca", &s.drillFeed}, {"corte", &s.cutter}, {"avanco_corte", &s.cutFeed}, {"passo", &s.stepDown}, {"ponte", &s.tabWidth},
             {"espessura", &s.thickness}, {"altura", &s.travel}})
        load(key, *to);
    s.passes = kept.value("voltas", s.passes).toInt();
    s.tabs = kept.value("pontes", s.tabs).toInt();
    s.spindle = kept.value("rotacao", s.spindle).toInt();
    showSettings(s);
    bits_->setText(kept.value("brocas").toString());
    controller_->setCurrentIndex(std::max(0, controller_->findData(kept.value("controle"))));
    filling_ = false;
    resizeToScreen(this, {1060, 700});
    refresh();
    steps_->setCurrentRow(0);
}

void MillDialog::showSettings(const MillSettings& s) {
    filling_ = true;
    toolType_->setCurrentIndex(s.vBit ? 0 : 1);
    for (auto [b, v] : std::initializer_list<std::pair<QDoubleSpinBox*, double>>{
             {tip_, s.tip}, {angle_, s.angle}, {flat_, s.flat}, {depth_, s.depth}, {passes_, s.passes}, {isolateFeed_, s.isolateFeed}, {plungeFeed_, s.plungeFeed},
             {drillFeed_, s.drillFeed}, {cutter_, s.cutter}, {cutFeed_, s.cutFeed}, {stepDown_, s.stepDown}, {tabs_, s.tabs}, {tabWidth_, s.tabWidth},
             {thickness_, s.thickness}, {travel_, s.travel}, {spindle_, s.spindle}})
        b->setValue(v);
}

MillSettings MillDialog::settings() const {
    MillSettings s;
    s.vBit = toolType_->currentIndex() == 0;
    s.tip = tip_->value();
    s.angle = angle_->value();
    s.flat = flat_->value();
    s.depth = depth_->value();
    s.passes = int(passes_->value());
    s.isolateFeed = isolateFeed_->value();
    s.plungeFeed = plungeFeed_->value();
    s.drillFeed = drillFeed_->value();
    s.cutter = cutter_->value();
    s.cutFeed = cutFeed_->value();
    s.stepDown = stepDown_->value();
    s.tabs = int(tabs_->value());
    s.tabWidth = tabWidth_->value();
    s.thickness = thickness_->value();
    s.travel = travel_->value();
    s.spindle = int(spindle_->value());
    // "0,8; 1 1,2": in any of these ways.
    for (const QString& one : bits_->text().split(QRegularExpression(QStringLiteral("[;\\s]+")), Qt::SkipEmptyParts)) {
        bool ok = false;
        const double d = QString(one).remove(QStringLiteral("mm")).replace(',', '.').toDouble(&ok);
        if (ok && d >= 0.1 && d <= 10) s.bits.push_back(d);
    }
    return s;
}

void MillDialog::keepSettings() const {
    const MillSettings s = settings();
    QSettings keep = appSettings();
    keep.beginGroup(QStringLiteral("fresa"));
    for (auto [key, v] : std::initializer_list<std::pair<const char*, QVariant>>{
             {"v", s.vBit}, {"ponta", s.tip}, {"angulo", s.angle}, {"reta", s.flat}, {"profundidade", s.depth}, {"voltas", s.passes}, {"avanco", s.isolateFeed},
             {"descida", s.plungeFeed}, {"descida_broca", s.drillFeed}, {"corte", s.cutter}, {"avanco_corte", s.cutFeed}, {"passo", s.stepDown}, {"pontes", s.tabs},
             {"ponte", s.tabWidth}, {"espessura", s.thickness}, {"altura", s.travel}, {"rotacao", s.spindle}, {"brocas", bits_->text()},
             {"controle", controller_->currentData()}})
        keep.setValue(QLatin1String(key), v);
}

QString MillDialog::jobName(const MillJob& job) const {
    const QString side = job.side == Side::Top ? tr("em cima") : tr("embaixo");
    switch (job.kind) {
    case MillJob::Kind::Align: return tr("Furos dos pinos de alinhar, fresa de %1").arg(inMm(job.tool));
    case MillJob::Kind::Isolate: return board_.rules.layers > 1 ? tr("Isolar as trilhas, %1").arg(side) : tr("Isolar as trilhas");
    case MillJob::Kind::Drill: return tr("Furar com broca de %1 (%n furo(s))", nullptr, job.holes).arg(inMm(job.tool));
    case MillJob::Kind::Cut: return tr("Cortar o contorno, fresa de %1").arg(inMm(job.tool));
    }
    return {};
}

QString MillDialog::fileName(int i) const {
    const MillJob& job = plan_.jobs[std::size_t(i)];
    QString what;
    switch (job.kind) {
    case MillJob::Kind::Align: what = tr("alinhar", "file name"); break;
    case MillJob::Kind::Isolate: what = job.side == Side::Top ? tr("isolar-cima", "file name") : tr("isolar-baixo", "file name"); break;
    case MillJob::Kind::Drill: what = tr("furar", "file name") + QStringLiteral("-%1mm").arg(job.tool); break;
    case MillJob::Kind::Cut: what = tr("cortar", "file name"); break;
    }
    // A language without Latin letters still gets a name that a machine reads.
    static const char* const spare[] = {"align", "isolate", "drill", "cut"};
    if (plain(what).size() < what.size()) what = QLatin1String(spare[int(job.kind)]) + (job.kind == MillJob::Kind::Drill ? QStringLiteral("-%1mm").arg(job.tool) : job.kind == MillJob::Kind::Isolate ? (job.side == Side::Top ? QStringLiteral("-top") : QStringLiteral("-bottom")) : QString());
    const auto& c = millControllers()[std::size_t(controller_->currentIndex())];
    return QStringLiteral("%1-%2%3").arg(i + 1).arg(what, QString::fromStdString(c.extension));
}

void MillDialog::refresh() {
    timer_->stop();
    const MillSettings s = settings();
    toolForm_->setRowVisible(tip_, s.vBit);
    toolForm_->setRowVisible(angle_, s.vBit);
    toolForm_->setRowVisible(flat_, !s.vBit);
    width_->setText(tr("A fresa tira %1 de largura nesta profundidade.").arg(inMm(s.isolationWidth())));
    plan_ = planMilling(board_, s);
    view_->set(board_, plan_);

    const int row = std::max(0, steps_->currentRow());
    {
        const QSignalBlocker still(steps_);
        steps_->clear();
        for (int i = 0; i < int(plan_.jobs.size()); ++i) {
            const auto& job = plan_.jobs[std::size_t(i)];
            const int minutes = std::max(1, int(std::ceil(job.minutes())));
            QString text = QStringLiteral("%1. %2 · ").arg(i + 1).arg(jobName(job)) + tr("cerca de %1 min").arg(minutes);
            if (i && plan_.jobs[std::size_t(i - 1)].side != job.side) text += QStringLiteral(" · ") + tr("vire a placa antes");
            steps_->addItem(text);
        }
    }
    steps_->setCurrentRow(std::min(row, steps_->count() - 1));
    view_->setJob(steps_->currentRow());

    // Once for each pair of nets, with a link to the place.
    QStringList lines;
    std::map<std::pair<std::string, std::string>, std::pair<std::size_t, int>> pairs;
    for (std::size_t i = 0; i < plan_.tight.size(); ++i) ++pairs.try_emplace({plan_.tight[i].a, plan_.tight[i].b}, i, 0).first->second.second;
    const auto net = [this](const std::string& n) { return n.empty() ? tr("um pad sem ligação") : QString::fromStdString(board_.netName(n)).toHtmlEscaped(); };
    int shown = 0;
    for (const auto& [pair, where] : pairs) {
        if (++shown > 3) continue;
        lines << QStringLiteral("<a href='%1' style='color:#ff6b6b'>%2</a>").arg(where.first).arg(tr("A fresa não cabe entre %1 e %2, e eles ficam em curto.").arg(net(pair.first), net(pair.second)));
    }
    if (shown > 3) lines << tr("E mais %n lugar(es).", nullptr, shown - 3);
    if (shown) lines << tr("Use uma ponta mais fina, corte mais raso ou afaste as trilhas.");
    for (const auto& b : plan_.wrongBits) lines << tr("Furo de %1: a broca mais próxima que você tem é a de %2.").arg(inMm(b.hole), inMm(b.used));
    if (!plan_.closed.empty()) lines << tr("A fresa de %1 não entra em %n recorte(s) do contorno, que vão ficar sem cortar.", nullptr, int(plan_.closed.size())).arg(inMm(s.cutter));
    problems_->setText(lines.join(QStringLiteral("<br>")));
    problems_->setVisible(!lines.isEmpty());
}

std::string MillDialog::instructions() const {
    const MillSettings s = settings();
    QStringList t;
    t << tr("%1: arquivos para fresar a placa").arg(name_) << QString();
    t << tr("Placa de %1 x %2, com %3 de espessura.").arg(inMm(toMm(board_.outline.width())), inMm(toMm(board_.outline.height())), inMm(s.thickness));
    t << tr("Use uma chapa com pelo menos 10 mm de sobra em cada lado, bem presa e plana, com uma madeira embaixo.") << QString();
    t << tr("Em todos os arquivos:");
    t << tr("- X0 Y0 é o canto de baixo, à esquerda, da placa. Não mude esse ponto até terminar.");
    t << tr("- Z0 é o topo do cobre. Trocou a fresa ou a broca? Acerte o Z0 de novo.");
    t << tr("- A primeira vez, rode com a fresa bem acima da placa, para ver se o caminho cabe.") << QString();
    for (int i = 0; i < int(plan_.jobs.size()); ++i) {
        const auto& job = plan_.jobs[std::size_t(i)];
        if (i == 0) t << (job.side == Side::Top ? tr("Prenda a chapa com a face de cima (a das peças) virada para você.") : tr("Prenda a chapa com a face de baixo (a das soldas) virada para você."));
        else if (plan_.jobs[std::size_t(i - 1)].side != job.side)
            t << tr("Vire a chapa da esquerda para a direita e encaixe nos mesmos pinos. X0 Y0 continua no mesmo lugar da mesa.");
        t << QStringLiteral("%1  %2").arg(fileName(i), jobName(job));
        if (job.kind == MillJob::Kind::Align) t << tr("   Ponha um pino de %1 em cada furo. Eles entram na madeira e guardam a posição.").arg(inMm(job.tool));
    }
    t << QString() << tr("As velocidades são valores de partida. Compare com o que o fabricante da sua fresa diz.");
    t << tr("O pó da placa faz mal: use máscara, óculos e aspirador.") << QString();
    return t.join('\n').toStdString();
}

QString MillDialog::save(const QString& parent, QString* error) {
    const QString base = plain(name_).isEmpty() ? QStringLiteral("placa") : plain(name_);
    QString folder = QDir(parent).filePath(base + QStringLiteral("-gcode"));
    for (int n = 2; QFileInfo::exists(folder); ++n) folder = QDir(parent).filePath(QStringLiteral("%1-gcode-%2").arg(base).arg(n));
    const auto fail = [&](const QString& path, const QString& why) {
        if (error) *error = tr("Não foi possível gravar em %1: %2.").arg(path, why);
        return QString();
    };
    if (!QDir().mkpath(folder)) return fail(folder, tr("sem permissão"));
    const auto write = [&](const QString& name, const std::string& text) {
        QSaveFile f(QDir(folder).filePath(name));
        if (f.open(QIODevice::WriteOnly) && f.write(QByteArray::fromStdString(text)) == qint64(text.size()) && f.commit()) return true;
        fail(f.fileName(), f.errorString());
        return false;
    };
    const MillSettings s = settings();
    const auto& controller = millControllers()[std::size_t(controller_->currentIndex())];
    for (int i = 0; i < int(plan_.jobs.size()); ++i) {
        const auto& job = plan_.jobs[std::size_t(i)];
        const std::vector<std::string> notes{"PiscaLab - " + plain(name_).toStdString(), plain(fileName(i)).toStdString(),
                                             "X0 Y0: lower left corner. Z0: top of the copper."};
        if (!write(fileName(i), millFile(controller, job, s, notes))) return {};
    }
    if (!write(tr("LEIA-ME.txt", "file name"), instructions())) return {};
    keepSettings();
    return saved_ = folder;
}

} // namespace simc::ui
