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

#include "PdfView.h"

#include "simc/library/Library.h"
#include "simc/modelgen/DatasheetText.h"
#include "simc/modelgen/ModelGen.h"

#include <QDialog>

#include <optional>
#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTabWidget;
class QToolButton;

namespace simc::ui {

// "Ler datasheet em PDF": the page on the left; on the right the values
// found in the tables, to tick and correct, and the points the user clicks
// on the Vf × If graph. Nothing is used without the user's confirmation,
// and the PDF stays where it is (only its path is kept in the variant).
class DatasheetDialog : public QDialog {
    Q_OBJECT
public:
    enum class Purpose {
        Variant,      // fills the variant open in the model editor
        Points,       // only the graph points, for the generator
        NewComponent, // makes a component for "Minha biblioteca"
    };
    // base: the kind being edited ("diode", "npn"...); for NewComponent it
    // is only the first guess, the PDF text corrects it.
    DatasheetDialog(Purpose purpose, const std::string& base, library::LibraryManager* libs, QWidget* parent = nullptr);

    bool openFile(const QString& path, QString* error = nullptr);
    // What the variant already says, to warn before mixing two datasheets.
    void setVariantInfo(const QString& manufacturer, const QString& partNumber);

    const std::string& base() const { return base_; }
    void setBase(const std::string& base);
    const std::vector<modelgen::Suggestion>& suggestions() const { return found_; }
    void setPart(const QString& part); // which part number of the PDF
    void setTicked(int row, bool on);
    bool ticked(int row) const;
    void setValueText(int row, const QString& text);
    QTableWidget* valueTable() const { return values_; }

    // Graph: the four axis marks (X1, X2, Y1, Y2), then the points.
    enum Step { X1, X2, Y1, Y2, Points };
    void setStep(Step step);
    Step step() const { return step_; }
    void pick(const QPointF& pagePoint);
    void setAxisValue(Step which, const QString& text);
    void setAxes(bool voltageOnX, bool logX, bool logY);
    std::vector<std::pair<double, double>> points() const; // current (A), voltage (V)
    const modelgen::DiodeFit& fit() const { return fit_; }
    int graphTemperature() const;
    PdfView* view() const { return view_; }

    bool wantsNewVariant() const;
    QString partNumber() const;
    QString sourceText(int page) const; // "arquivo.pdf, pág. 3"
    QString graphSource() const;
    // Writes the ticked values (not the graph) into the variant.
    void applyTo(library::Variant& v) const;
    // NewComponent: the component, with the fit of the graph when there is one.
    library::ComponentDef makeComponent(const QString& name) const;

signals:
    void librarySaved();

private:
    QWidget* makeValuesTab();
    QWidget* makeGraphTab();
    void readTables();
    void fillTable();
    void updateRow(int row);
    void updateGraph();
    void updateNotes();
    void chooseFile();
    void accepted();
    bool saveComponent();
    bool isDiodeBase() const;
    std::optional<double> cellValue(int row) const;
    modelgen::AxisCalibration axis(bool x) const;

    Purpose purpose_;
    std::string base_;
    library::LibraryManager* libs_;
    PdfFile file_;
    QString path_;
    modelgen::DatasheetInfo info_;
    std::vector<modelgen::Suggestion> found_;
    std::vector<std::vector<modelgen::TextWord>> words_; // per page
    bool hasText_ = false;
    bool filling_ = false;
    QString variantMaker_, variantPart_;

    struct GraphPoint {
        QPointF pos;
    };
    std::optional<QPointF> axisPos_[4];
    std::vector<GraphPoint> clicked_;
    int graphPage_ = 0;
    Step step_ = X1;
    modelgen::DiodeFit fit_;

    PdfView* view_ = nullptr;
    QLabel* pageLabel_ = nullptr;
    QLabel* fileLabel_ = nullptr;
    QTabWidget* tabs_ = nullptr;
    QComboBox* kind_ = nullptr;
    QComboBox* part_ = nullptr;
    QLineEdit* maker_ = nullptr;
    QLineEdit* revision_ = nullptr;
    QTableWidget* values_ = nullptr;
    QLabel* valuesNote_ = nullptr;
    QCheckBox* newVariant_ = nullptr;
    QLabel* stepLabel_ = nullptr;
    QPushButton* stepButtons_[4] = {};
    QLineEdit* axisEdits_[4] = {};
    QComboBox* xIs_ = nullptr;
    QComboBox* currentUnit_ = nullptr;
    QCheckBox* logX_ = nullptr;
    QCheckBox* logY_ = nullptr;
    QSpinBox* temperature_ = nullptr;
    QTableWidget* points_ = nullptr;
    QLabel* fitLabel_ = nullptr;
    QPushButton* okButton_ = nullptr;
};

} // namespace simc::ui
