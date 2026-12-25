// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "StartPage.h"

#include "Brand.h"
#include "Icons.h"
#include "Language.h"
#include "Theme.h"
#include "Project.h"
#include "ProjectCard.h"
#include "SchematicFile.h"
#include "SchematicView.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QUrl>
#include <QVBoxLayout>

namespace simc::ui {

namespace {
constexpr QSize kPicture(320, 150); // a bit larger than the card area
constexpr double kPictureDetail = 1.5; // stays sharp in the wide cards of a large monitor

class LogoWidget : public QWidget {
public:
    explicit LogoWidget(int size) {
        setFixedSize(size, size);
        setStyleSheet(QStringLiteral("background: transparent;")); // the side bar shows through
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        Brand::paintLogo(p, rect());
    }
};

class NameWidget : public QWidget {
public:
    explicit NameWidget(int width) {
        setFixedSize(width, qRound(width / Brand::nameRatio()));
        setAccessibleName(Brand::name());
        setStyleSheet(QStringLiteral("background: transparent;")); // the side bar shows through
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        Brand::paintName(p, rect());
    }
};

// The side bar never makes the window taller than a small screen: first the
// drawing of the logo goes away (the name stays) and then it scrolls.
class SideScroll : public QScrollArea {
public:
    static constexpr int kWidth = 272;

    SideScroll(QWidget* side, QWidget* logo) : logo_(logo) {
        setObjectName(QStringLiteral("startSideScroll"));
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setWidgetResizable(true);
        setWidget(side);
        setFixedWidth(kWidth);
    }

protected:
    void resizeEvent(QResizeEvent* e) override {
        QScrollArea::resizeEvent(e);
        fit();
    }
    bool eventFilter(QObject* o, QEvent* e) override {
        // The style sheet and the fonts change the height it needs.
        const bool r = QScrollArea::eventFilter(o, e);
        if (o == widget() && e->type() == QEvent::LayoutRequest) fit();
        return r;
    }

private:
    void fit() {
        if (!widget() || fitting_) return;
        fitting_ = true;
        logo_->show();
        widget()->layout()->activate();
        if (widget()->minimumSizeHint().height() > height()) {
            logo_->hide();
            widget()->layout()->activate();
        }
        const bool scrolls = widget()->minimumSizeHint().height() > height();
        setFixedWidth(kWidth + (scrolls ? verticalScrollBar()->sizeHint().width() : 0));
        fitting_ = false;
    }

    QWidget* logo_;
    bool fitting_ = false;
};

QString openedText(const QDateTime& when) {
    if (!when.isValid()) return {};
    const QLocale locale;
    const qint64 days = when.date().daysTo(QDate::currentDate());
    const QString hour = locale.toString(when.time(), QStringLiteral("HH:mm"));
    if (days == 0) return StartPage::tr("hoje, %1").arg(hour);
    if (days == 1) return StartPage::tr("ontem, %1").arg(hour);
    return locale.toString(when.date(), QStringLiteral("dd/MM/yyyy"));
}

// The background, a wire, a signal and the text of a theme, side by side.
QIcon themeSample(const QString& id) {
    QPixmap pm(80, 32);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(Theme::colorIn(id, 0x5b6577), 2));
    p.setBrush(Theme::colorIn(id, 0x10151f));
    p.drawRoundedRect(QRectF(1, 1, 78, 30), 6, 6);
    p.setPen(Qt::NoPen);
    int x = 18;
    for (QRgb c : {0x7aa2f7, 0x2fd27a, 0xe6eaf2}) {
        p.setBrush(Theme::colorIn(id, c));
        p.drawEllipse(QPointF(x, 16), 7, 7);
        x += 22;
    }
    p.end();
    return QIcon(pm);
}

QString shortPath(const QString& path) {
    const QString home = QDir::homePath();
    return path.startsWith(home + QLatin1Char('/')) ? QStringLiteral("~") + path.mid(home.size()) : path;
}
} // namespace

StartPage::StartPage(const QVector<ExampleInfo>& examples, QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("startPage"));
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    row->addWidget(buildSideBar());

    auto* content = new QWidget;
    auto* col = new QVBoxLayout(content);
    col->setContentsMargins(28, 22, 28, 28);
    col->setSpacing(10);
    auto heading = [&](const QString& text) {
        auto* l = new QLabel(text);
        l->setObjectName(QStringLiteral("startHeading"));
        col->addWidget(l);
    };
    heading(tr("Projetos recentes"));

    empty_ = new QFrame;
    empty_->setObjectName(QStringLiteral("startEmpty"));
    auto* emptyRow = new QVBoxLayout(empty_);
    emptyRow->setContentsMargins(20, 26, 20, 26);
    auto* emptyText = new QLabel(tr("Seus projetos vão aparecer aqui.\nCrie o primeiro ou abra um dos exemplos abaixo."));
    emptyText->setObjectName(QStringLiteral("help"));
    emptyText->setAlignment(Qt::AlignCenter);
    emptyRow->addWidget(emptyText);
    col->addWidget(empty_);
    recent_ = new CardGrid;
    col->addWidget(recent_);

    col->addSpacing(14);
    heading(tr("Exemplos prontos"));
    examples_ = new CardGrid;
    QVector<ProjectCard*> cards;
    for (const auto& ex : examples) {
        auto* card = new ProjectCard(ex.title, ex.description);
        card->setObjectName(QStringLiteral("example-") + ex.id);
        card->setToolTip(ex.description);
        card->setPicture(SchematicView::picture(ex.build(), kPicture, kPictureDetail * devicePixelRatioF()));
        connect(card, &ProjectCard::clicked, this, [this, id = ex.id] { emit exampleChosen(id); });
        cards.push_back(card);
    }
    examples_->setCards(cards);
    col->addWidget(examples_);
    col->addStretch(1);

    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(content);
    row->addWidget(scroll, 1);
    refresh();
}

QWidget* StartPage::buildSideBar() {
    auto* side = new QFrame;
    side->setObjectName(QStringLiteral("startSide"));
    auto* col = new QVBoxLayout(side);
    col->setContentsMargins(22, 28, 22, 18);
    col->setSpacing(8);

    auto* logo = new LogoWidget(92);
    col->addWidget(logo);
    col->addSpacing(6);
    auto* name = new NameWidget(228);
    name->setObjectName(QStringLiteral("startName"));
    col->addWidget(name);
    auto* tagline = new QLabel(Brand::tagline());
    tagline->setObjectName(QStringLiteral("help"));
    tagline->setWordWrap(true);
    col->addWidget(tagline);
    col->addSpacing(18);

    auto button = [&](const char* id, const QString& icon, const QString& text, const QString& tip, void (StartPage::*sig)()) {
        auto* b = new QPushButton(text);
        b->setObjectName(QString::fromLatin1(id));
        if (!icon.isEmpty()) b->setIcon(lineIcon(icon));
        b->setIconSize({22, 22});
        b->setToolTip(tip);
        b->setCursor(Qt::PointingHandCursor);
        b->setAutoDefault(true); // Enter works too
        connect(b, &QPushButton::clicked, this, sig);
        col->addWidget(b);
    };
    button("startNew", {}, tr("Novo projeto"), tr("Dá um nome, escolhe a pasta e abre o editor (Ctrl+N)"),
           &StartPage::newProjectRequested);
    button("startOpen", QStringLiteral("folder"), tr("Abrir projeto…"), tr("Abre um arquivo .simc (Ctrl+O)"),
           &StartPage::openRequested);
    button("startBlank", QStringLiteral("wire"), tr("Circuito rápido"),
           tr("Abre o editor vazio, sem criar pasta. Você escolhe onde salvar depois."), &StartPage::blankRequested);
    col->addSpacing(16);
    button("startLibraries", QStringLiteral("library"), tr("Bibliotecas"), tr("Ver e organizar as bibliotecas de componentes"),
           &StartPage::librariesRequested);
    button("startCreate", QStringLiteral("chip"), tr("Criar componente"), tr("Fazer um componente ou uma placa sua"),
           &StartPage::createComponentRequested);
    col->addStretch(1);
    auto choice = [&](const char* id, const QString& label, const auto& items, const QString& current,
                      void (StartPage::*sig)(const QString&), auto iconOf) {
        auto* title = new QLabel(label);
        title->setObjectName(QStringLiteral("help"));
        col->addWidget(title);
        auto* box = new QComboBox;
        box->setObjectName(QString::fromLatin1(id));
        box->setAccessibleName(label);
        box->setIconSize({40, 16});
        for (const auto& [value, name] : items) box->addItem(iconOf(value), name, value);
        box->setCurrentIndex(box->findData(current));
        connect(box, &QComboBox::activated, this, [this, box, sig] { emit(this->*sig)(box->currentData().toString()); });
        col->addWidget(box);
    };
    choice("startTheme", tr("Tema"), Theme::all(), Theme::current(), &StartPage::themeChosen, themeSample);
    choice("startLanguage", tr("Idioma (Language)"), Language::all(), Language::current(), &StartPage::languageChosen,
           [](const QString&) { return QIcon(); });
    col->addSpacing(6);
    auto* version = new QLabel(tr("Versão %1 · GPLv3").arg(QStringLiteral(SIMC_VERSION)));
    version->setObjectName(QStringLiteral("help"));
    col->addWidget(version);
    return new SideScroll(side, logo);
}

void StartPage::refresh() {
    QVector<ProjectCard*> cards;
    for (const auto& entry : RecentProjects::list()) {
        const QFileInfo info(entry.path);
        auto* card = new ProjectCard(info.completeBaseName(), openedText(entry.opened));
        card->setRemovable(true);
        card->setToolTip(shortPath(entry.path));
        card->setStatusTip(shortPath(entry.path));
        Schematic s;
        const bool exists = info.exists();
        if (!exists)
            card->setPicture({}, tr("Arquivo não encontrado. Ele foi movido, renomeado ou apagado."));
        else if (SchematicFile::load(s, entry.path, nullptr))
            card->setPicture(SchematicView::picture(s, kPicture, kPictureDetail * devicePixelRatioF()));
        else
            card->setPicture({}, tr("Não consegui ler este arquivo."));

        const QString path = entry.path;
        auto forget = [this, path] {
            RecentProjects::remove(path);
            refresh();
        };
        connect(card, &ProjectCard::clicked, this, [this, path] { emit projectChosen(path); });
        connect(card, &ProjectCard::removeRequested, this, forget);
        card->setContextMenuPolicy(Qt::ActionsContextMenu);
        auto* open = new QAction(tr("Abrir"), card);
        open->setEnabled(exists);
        connect(open, &QAction::triggered, this, [this, path] { emit projectChosen(path); });
        auto* folder = new QAction(tr("Abrir a pasta do projeto"), card);
        folder->setEnabled(info.dir().exists());
        connect(folder, &QAction::triggered, this,
                [path] { QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath())); });
        auto* remove = new QAction(tr("Tirar da lista (não apaga o arquivo)"), card);
        connect(remove, &QAction::triggered, this, forget);
        card->addActions({open, folder, remove});
        cards.push_back(card);
    }
    empty_->setVisible(cards.isEmpty());
    recent_->setVisible(!cards.isEmpty());
    recent_->setCards(cards);
}

} // namespace simc::ui
