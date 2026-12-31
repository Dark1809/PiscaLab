// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "SheetDialog.h"

#include "Language.h"
#include "SchematicPrint.h"
#include "SchematicView.h"
#include "ScreenFit.h"
#include "SheetPainter.h"
#include "Theme.h"
#include "UiText.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QToolButton>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace simc::ui {

namespace {

QString paperText(DrawingSheet::Paper p) {
    const DrawingSheet::Size s = DrawingSheet::paperSize(p, true);
    return QStringLiteral("%1 (%2 × %3 mm)").arg(QLatin1String(DrawingSheet::paperName(p))).arg(s.w).arg(s.h);
}

QComboBox* paperBox(DrawingSheet::Paper current) {
    auto* box = new QComboBox;
    box->setObjectName(QStringLiteral("sheetPaper"));
    for (int i = 0; i < DrawingSheet::kPapers; ++i) box->addItem(paperText(DrawingSheet::Paper(i)), i);
    box->setCurrentIndex(int(current));
    return box;
}

QDialogButtonBox* dialogButtons(QDialog* d, const QString& accept) {
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Cancel)->setText(SheetDialog::tr("Cancelar"));
    buttons->button(QDialogButtonBox::Cancel)->setIcon({});
    auto* ok = buttons->addButton(accept, QDialogButtonBox::AcceptRole);
    ok->setObjectName(QStringLiteral("primaryButton"));
    ok->setDefault(true);
    QObject::connect(buttons, &QDialogButtonBox::accepted, d, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, d, &QDialog::reject);
    return buttons;
}

QString outsideText(const Schematic& s) {
    const QStringList out = SchematicView::outOfSheet(s);
    if (out.isEmpty()) return {};
    return SheetDialog::tr("Não cabe na moldura: %1. Escolha um papel maior ou um desenho menor.")
        .arg(out.size() > 6 ? out.mid(0, 6).join(QStringLiteral(", ")) + QStringLiteral("…") : out.join(QStringLiteral(", ")));
}

void say(QLabel* label, const QString& text, bool problem) {
    label->setObjectName(problem ? QStringLiteral("error") : QStringLiteral("help"));
    label->setStyleSheet(QString()); // picks the colour of the new name
    label->setText(text);
}

} // namespace

// --- preview ----------------------------------------------------------------

PagePreview::PagePreview(QWidget* parent) : QWidget(parent) { setMinimumSize(320, 240); }

void PagePreview::show(const Schematic& s, DrawingSheet::Paper paper, bool colour) {
    paper_ = paper;
    schematic_ = s;
    colour_ = colour;
    update();
}

void PagePreview::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const QImage page = SchematicPrint::preview(schematic_, size() - QSize(8, 8), devicePixelRatioF(), paper_, colour_);
    const QSizeF s = page.deviceIndependentSize();
    const QRectF r(QPointF((width() - s.width()) / 2, (height() - s.height()) / 2), s);
    p.drawImage(r.topLeft(), page);
    p.setPen(themed(0x3a4455));
    p.drawRect(r);
}

// --- sheet ------------------------------------------------------------------

DrawingSheet SheetDialog::suggested(const Schematic& s, const QString& title) {
    const QSettings kept = appSettings();
    DrawingSheet sheet;
    sheet.shown = true;
    sheet.title = title.toStdString();
    sheet.company = kept.value(QStringLiteral("folha/empresa")).toString().toStdString();
    sheet.author = kept.value(QStringLiteral("folha/autor")).toString().toStdString();
    if (const QByteArray logo = kept.value(QStringLiteral("folha/logo")).toByteArray(); !logo.isEmpty())
        sheet.logo = std::make_shared<const std::string>(logo.toStdString());
    sheet.date = QDate::currentDate().toString(Qt::ISODate).toStdString();
    sheet.revision = "A";
    const QRectF box = SchematicView::drawingArea(s);
    // A small drawing comes out larger, easier to read.
    sheet.step = 2.5;
    if (!sheet.fits(box.width(), box.height())) sheet.step = 2.0;
    sheet.paper = sheet.smallestPaper(box.width(), box.height());
    sheet.centreOn(box.x(), box.y(), box.width(), box.height());
    return sheet;
}

SheetDialog::SheetDialog(const Schematic& s, const QString& name, QWidget* parent) : QDialog(parent), schematic_(s) {
    setWindowTitle(tr("Folha do esquema"));
    resizeToScreen(this, {1040, 620});
    const bool had = s.sheet().shown;
    const DrawingSheet start = had ? s.sheet() : suggested(s, name);
    schematic_.setSheet(start);
    logo_ = start.logo;

    auto* col = new QVBoxLayout(this);
    col->setContentsMargins(20, 18, 20, 16);
    col->setSpacing(10);
    shown_ = new QCheckBox(tr("Desenhar numa folha, com moldura e legenda"));
    shown_->setObjectName(QStringLiteral("sheetShown"));
    shown_->setChecked(true);
    pageBox_ = new QWidget;
    auto* pageRow = new QHBoxLayout(pageBox_);
    pageRow->setContentsMargins(0, 0, 0, 4);
    pageRow->setSpacing(10);
    pageName_ = new QLineEdit;
    pageName_->setObjectName(QStringLiteral("pageName"));
    pageName_->setMaxLength(60);
    links_ = new QListWidget;
    links_->setObjectName(QStringLiteral("pageLinks"));
    links_->setFixedHeight(78);
    linkText_ = new QLabel(tr("Folhas ligadas são um circuito só: rodam juntas, e os rótulos com o mesmo nome se conectam de uma para a outra."));
    linkText_->setWordWrap(true);
    linkText_->setObjectName(QStringLiteral("help"));
    auto* named = new QVBoxLayout;
    named->addWidget(new QLabel(tr("Nome da folha")));
    named->addWidget(pageName_);
    named->addStretch();
    pageRow->addLayout(named, 2);
    auto* joined = new QVBoxLayout;
    joined->addWidget(new QLabel(tr("Ligada com")));
    joined->addWidget(links_);
    pageRow->addLayout(joined, 2);
    pageRow->addWidget(linkText_, 3, Qt::AlignVCenter);
    pageBox_->hide();
    col->addWidget(pageBox_);
    col->addWidget(shown_);

    auto* row = new QHBoxLayout;
    row->setSpacing(18);
    fields_ = new QWidget;
    fields_->setFixedWidth(400);
    auto* form = new QFormLayout(fields_);
    form->setContentsMargins(0, 0, 0, 0);
    form->setVerticalSpacing(8);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    paper_ = paperBox(start.paper);
    direction_ = new QComboBox;
    direction_->setObjectName(QStringLiteral("sheetDirection"));
    direction_->addItem(tr("Deitada (paisagem)"), true);
    direction_->addItem(tr("Em pé (retrato)"), false);
    direction_->setCurrentIndex(start.landscape ? 0 : 1);
    step_ = new QComboBox;
    step_->setObjectName(QStringLiteral("sheetStep"));
    step_->addItem(tr("Pequeno (cabe mais)"), 1.5);
    step_->addItem(tr("Normal"), 2.0);
    step_->addItem(tr("Grande (fácil de ler)"), 2.5);
    if (step_->findData(start.step) < 0) step_->addItem(tr("%1 mm por ponto da grade").arg(QLocale().toString(start.step)), start.step);
    step_->setCurrentIndex(step_->findData(start.step));
    centre_ = new QCheckBox(tr("Centralizar o desenho na folha"));
    centre_->setObjectName(QStringLiteral("sheetCentre"));
    centre_->setChecked(!had);

    auto edit = [](const char* id, const std::string& text) {
        auto* e = new QLineEdit(QString::fromStdString(text));
        e->setObjectName(QLatin1String(id));
        e->setMaxLength(120);
        return e;
    };
    title_ = edit("sheetTitle", start.title);
    company_ = edit("sheetCompany", start.company);
    author_ = edit("sheetAuthor", start.author);
    number_ = edit("sheetNumber", start.number);
    revision_ = edit("sheetRevision", start.revision);
    date_ = new QDateEdit;
    date_->setObjectName(QStringLiteral("sheetDate"));
    date_->setCalendarPopup(true);
    const QDate day = QDate::fromString(QString::fromStdString(start.date), Qt::ISODate);
    date_->setDate(day.isValid() ? day : QDate::currentDate());

    auto* logoRow = new QHBoxLayout;
    logoView_ = new QLabel;
    logoView_->setFixedSize(110, 48);
    logoView_->setAlignment(Qt::AlignCenter);
    auto* choose = new QPushButton(tr("Escolher…"));
    choose->setAutoDefault(false);
    auto* remove = new QPushButton(tr("Tirar"));
    remove->setObjectName(QStringLiteral("sheetNoLogo"));
    remove->setAutoDefault(false);
    removeLogo_ = remove;
    logoRow->addWidget(logoView_);
    logoRow->addWidget(choose);
    logoRow->addWidget(remove);
    logoRow->addStretch();

    form->addRow(tr("Papel"), paper_);
    form->addRow(tr("Posição"), direction_);
    form->addRow(tr("Desenho"), step_);
    form->addRow(QString(), centre_);
    form->addRow(tr("Título"), title_);
    form->addRow(tr("Empresa"), company_);
    form->addRow(tr("Logo"), logoRow);
    form->addRow(tr("Desenhado por"), author_);
    form->addRow(tr("Data"), date_);
    form->addRow(tr("Número"), number_);
    form->addRow(tr("Revisão"), revision_);
    row->addWidget(fields_, 0, Qt::AlignTop);
    preview_ = new PagePreview;
    row->addWidget(preview_, 1);
    col->addLayout(row, 1);
    message_ = new QLabel;
    message_->setWordWrap(true);
    col->addWidget(message_);
    col->addWidget(dialogButtons(this, tr("Usar esta folha")));

    connect(shown_, &QCheckBox::toggled, this, &SheetDialog::refresh);
    connect(centre_, &QCheckBox::toggled, this, &SheetDialog::refresh);
    for (QComboBox* b : {paper_, direction_, step_}) connect(b, &QComboBox::currentIndexChanged, this, &SheetDialog::sizeChanged);
    for (QLineEdit* e : {title_, company_, author_, number_, revision_}) connect(e, &QLineEdit::textChanged, this, &SheetDialog::refresh);
    connect(date_, &QDateEdit::dateChanged, this, &SheetDialog::refresh);
    connect(choose, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Escolher o logo"), QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
                                                          tr("Imagem (*.png *.jpg *.jpeg *.bmp *.gif)"));
        if (!path.isEmpty()) useLogo(path);
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        logo_.reset();
        refresh();
    });
    title_->setFocus();
    refresh();
}

void SheetDialog::setPages(const Schematic& s, int slot) {
    setWindowTitle(tr("Propriedades da folha"));
    links_->clear();
    const auto& pages = s.pages();
    for (int i = 0; i < int(pages.size()); ++i) {
        if (pages[i].slot == slot) {
            pageName_->setText(UiText::pageName(s, i));
            continue;
        }
        auto* item = new QListWidgetItem(UiText::pageName(s, i), links_);
        item->setData(Qt::UserRole, pages[i].slot);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
        item->setCheckState(s.linked(slot, pages[i].slot) ? Qt::Checked : Qt::Unchecked);
    }
    pageBox_->show();
}

QString SheetDialog::pageName() const { return pageName_->text().trimmed(); }

std::map<int, bool> SheetDialog::links() const {
    std::map<int, bool> out;
    for (int i = 0; i < links_->count(); ++i) out[links_->item(i)->data(Qt::UserRole).toInt()] = links_->item(i)->checkState() == Qt::Checked;
    return out;
}

void SheetDialog::setShown(bool on) { shown_->setChecked(on); }

void SheetDialog::useLogo(const QString& path) {
    QString error;
    if (auto read = SheetPainter::readLogo(path, &error)) {
        logo_ = std::move(read);
        refresh();
    } else {
        QMessageBox::warning(this, tr("Logo"), error);
    }
}

DrawingSheet SheetDialog::sheet() const {
    DrawingSheet s = schematic_.sheet();
    s.shown = shown_->isChecked();
    s.paper = DrawingSheet::Paper(paper_->currentData().toInt());
    s.landscape = direction_->currentData().toBool();
    s.step = step_->currentData().toDouble();
    auto text = [](const QLineEdit* e) { return e->text().trimmed().toStdString(); };
    s.title = text(title_);
    s.company = text(company_);
    s.author = text(author_);
    s.number = text(number_);
    s.revision = text(revision_);
    s.date = date_->date().toString(Qt::ISODate).toStdString();
    s.logo = logo_;
    if (centre_->isChecked()) {
        const QRectF box = SchematicView::drawingArea(schematic_);
        s.centreOn(box.x(), box.y(), box.width(), box.height());
    }
    return s;
}

// A page of another size would leave the drawing in a corner.
void SheetDialog::sizeChanged() {
    centre_->setChecked(true);
    refresh();
}

void SheetDialog::refresh() {
    fields_->setEnabled(shown_->isChecked());
    preview_->setVisible(shown_->isChecked());
    removeLogo_->setEnabled(bool(logo_));
    Schematic now = schematic_;
    now.setSheet(sheet());
    const QImage image = SheetPainter::logo(now.sheet());
    logoView_->setStyleSheet(image.isNull() ? QString() : QStringLiteral("background: white;"));
    if (image.isNull()) {
        logoView_->setPixmap({});
        logoView_->setText(tr("sem logo"));
    } else {
        const double ratio = devicePixelRatioF();
        QPixmap pm = QPixmap::fromImage(image.scaled((logoView_->size() - QSize(6, 6)) * ratio, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        pm.setDevicePixelRatio(ratio);
        logoView_->setPixmap(pm);
    }
    preview_->show(now, now.sheet().paper, true);
    const QString out = outsideText(now);
    say(message_, !shown_->isChecked() ? tr("O esquema fica sem folha. O circuito não muda.")
                  : out.isEmpty()      ? tr("Para mudar a legenda depois, dê dois cliques nela.")
                                       : out,
        !out.isEmpty());
}

void SheetDialog::accept() {
    if (shown_->isChecked()) {
        QSettings keep = appSettings();
        keep.setValue(QStringLiteral("folha/empresa"), company_->text().trimmed());
        keep.setValue(QStringLiteral("folha/autor"), author_->text().trimmed());
        keep.setValue(QStringLiteral("folha/logo"), logo_ ? QByteArray::fromStdString(*logo_) : QByteArray());
    }
    QDialog::accept();
}

// --- PDF --------------------------------------------------------------------

PrintDialog::PrintDialog(const Schematic& s, int slot, QWidget* parent) : QDialog(parent), schematic_(s) {
    const bool several = s.pages().size() > 1;
    for (int i = 0; i < int(s.pages().size()); ++i)
        if (s.pages()[i].slot == slot) shown_ = i;
    own_ = shown_;
    setWindowTitle(tr("Exportar o esquema em PDF"));
    resizeToScreen(this, {820, 640});
    auto* col = new QVBoxLayout(this);
    col->setContentsMargins(20, 18, 20, 16);
    col->setSpacing(10);
    auto* form = new QFormLayout;
    form->setVerticalSpacing(8);
    which_ = new QComboBox;
    which_->setObjectName(QStringLiteral("printPages"));
    if (several) {
        which_->addItem(tr("Todas (%1 páginas)").arg(s.pages().size()), true);
        which_->addItem(tr("Só esta: %1").arg(UiText::pageName(s, own_)), false);
        form->addRow(tr("Folhas"), which_);
    }
    paper_ = paperBox(s.sheet(s.pages()[own_].slot).paper);
    if (several) {
        paper_->insertItem(0, tr("O de cada folha"), -1);
        paper_->setCurrentIndex(0);
    }
    colour_ = new QComboBox;
    colour_->setObjectName(QStringLiteral("printColour"));
    colour_->addItem(tr("Colorido"), true);
    colour_->addItem(tr("Preto e branco"), false);
    if (!appSettings().value(QStringLiteral("folha/colorido"), true).toBool()) colour_->setCurrentIndex(1);
    form->addRow(tr("Papel da impressão"), paper_);
    form->addRow(tr("Cores"), colour_);
    col->addLayout(form);
    preview_ = new PagePreview;
    col->addWidget(preview_, 1);
    turn_ = new QWidget;
    auto* turning = new QHBoxLayout(turn_);
    turning->setContentsMargins(0, 0, 0, 0);
    turning->addStretch();
    place_ = new QLabel;
    for (const int by : {-1, 1}) {
        auto* b = new QToolButton;
        b->setObjectName(by < 0 ? QStringLiteral("printBack") : QStringLiteral("printNext"));
        b->setArrowType(by < 0 ? Qt::LeftArrow : Qt::RightArrow);
        b->setToolTip(by < 0 ? tr("Folha anterior") : tr("Próxima folha"));
        connect(b, &QToolButton::clicked, this, [this, by] {
            const int n = int(schematic_.pages().size());
            shown_ = (shown_ + by + n) % n;
            refresh();
        });
        turning->addWidget(b);
        if (by < 0) turning->addWidget(place_);
    }
    turning->addStretch();
    col->addWidget(turn_);
    message_ = new QLabel;
    message_->setWordWrap(true);
    col->addWidget(message_);
    col->addWidget(dialogButtons(this, tr("Salvar PDF…")));
    if (several) connect(which_, &QComboBox::currentIndexChanged, this, &PrintDialog::refresh);
    connect(paper_, &QComboBox::currentIndexChanged, this, &PrintDialog::refresh);
    connect(colour_, &QComboBox::currentIndexChanged, this, &PrintDialog::refresh);
    connect(this, &QDialog::accepted, this, [this] { appSettings().setValue(QStringLiteral("folha/colorido"), colour()); });
    refresh();
}

std::optional<DrawingSheet::Paper> PrintDialog::paper() const {
    const int p = paper_->currentData().toInt();
    return p < 0 ? std::nullopt : std::optional(DrawingSheet::Paper(p));
}

Schematic PrintDialog::chosen() const {
    return which_->count() == 0 || which_->currentData().toBool() ? schematic_ : schematic_.only({schematic_.pages()[own_].slot});
}

bool PrintDialog::colour() const { return colour_->currentData().toBool(); }

void PrintDialog::refresh() {
    const bool all = which_->count() > 0 && which_->currentData().toBool();
    turn_->setVisible(all);
    if (!all) shown_ = own_;
    const Schematic now = schematic_.only({schematic_.pages()[shown_].slot});
    const DrawingSheet sheet = now.sheet();
    const auto on = paper().value_or(sheet.paper);
    place_->setText(QStringLiteral("%1 (%2/%3)").arg(UiText::pageName(schematic_, shown_)).arg(sheet.place).arg(sheet.total));
    preview_->show(now, on, colour());
    const double k = SchematicPrint::enlargement(sheet, on);
    const QString own = QLatin1String(DrawingSheet::paperName(sheet.paper));
    const QString percent = QLocale().toString(qRound(k * 100));
    QString text = tr("Na impressora, escolha o papel %1 e o tamanho real (100 %).").arg(QLatin1String(DrawingSheet::paperName(on)));
    if (k > 1.01) text += ' ' + tr("A folha %1 sai ampliada inteira, com %2 % do tamanho.").arg(own, percent);
    if (k < 0.99) text += ' ' + tr("A folha %1 sai reduzida inteira, com %2 % do tamanho: confira se dá para ler.").arg(own, percent);
    const QString out = outsideText(now);
    say(message_, out.isEmpty() ? text : out, !out.isEmpty());
}

} // namespace simc::ui
