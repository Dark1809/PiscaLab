// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#pragma once

#include "simc/core/Schematic.h"

#include <QDialog>

#include <map>
#include <optional>

class QCheckBox;
class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QListWidget;

namespace simc::ui {

// A picture of the printed page that follows the size of the window.
class PagePreview : public QWidget {
    Q_OBJECT
public:
    explicit PagePreview(QWidget* parent = nullptr);
    void show(const Schematic& s, DrawingSheet::Paper paper, bool colour);

protected:
    void paintEvent(QPaintEvent*) override;

private:
    Schematic schematic_;
    DrawingSheet::Paper paper_ = DrawingSheet::Paper::A4;
    bool colour_ = true;
};

// The page of the schematic: paper, title block and logo.
class SheetDialog : public QDialog {
    Q_OBJECT
public:
    // `name` is the title suggested for a circuit without a sheet.
    SheetDialog(const Schematic& s, const QString& name, QWidget* parent = nullptr);

    // The properties of one sheet among others: also its name and the ones it
    // is linked with. `s` has all of them.
    void setPages(const Schematic& s, int slot);
    QString pageName() const;           // empty without setPages()
    std::map<int, bool> links() const; // of the other sheets
    void setShown(bool on);

    DrawingSheet sheet() const;
    void accept() override; // also keeps the company for the next circuits
    void useLogo(const QString& path);

    // A new sheet for this drawing: paper where it fits, and the company,
    // logo and author of the last one.
    static DrawingSheet suggested(const Schematic& s, const QString& title);

private:
    void refresh();
    void sizeChanged();

    Schematic schematic_;
    std::shared_ptr<const std::string> logo_;
    QCheckBox* shown_;
    QWidget* pageBox_;
    QLineEdit* pageName_;
    QLabel* linkText_;
    QListWidget* links_;
    QComboBox* paper_;
    QComboBox* direction_;
    QComboBox* step_;
    QCheckBox* centre_;
    QLineEdit* title_;
    QLineEdit* company_;
    QLineEdit* author_;
    QLineEdit* number_;
    QLineEdit* revision_;
    QDateEdit* date_;
    QLabel* logoView_;
    QWidget* removeLogo_;
    QWidget* fields_;
    QLabel* message_;
    PagePreview* preview_;
};

// What goes to the PDF.
class PrintDialog : public QDialog {
    Q_OBJECT
public:
    // `slot`: the sheet that the preview begins with.
    explicit PrintDialog(const Schematic& s, int slot = -1, QWidget* parent = nullptr);
    std::optional<DrawingSheet::Paper> paper() const; // none: of each sheet
    Schematic chosen() const;                         // all the sheets or only that one
    bool colour() const;

private:
    void refresh();
    Schematic schematic_;
    int own_ = 0;   // the sheet of "only this one"
    int shown_ = 0; // place of the one in the preview
    QComboBox* which_;
    QWidget* turn_;
    QLabel* place_;
    QComboBox* paper_;
    QComboBox* colour_;
    QLabel* message_;
    PagePreview* preview_;
};

} // namespace simc::ui
