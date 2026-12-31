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

#include "OwnFootprints.h"

#include "simc/core/BoxPart.h"
#include "simc/library/Library.h"

#include <QDialog>
#include <QWidget>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class QTableWidget;
class QVBoxLayout;

namespace simc {
class Schematic;
}

namespace simc::ui {

class FootprintView;
class ValueEdit;

// Draws the box symbol of a definition, as it will look in the circuit.
class BoxPreview : public QWidget {
public:
    explicit BoxPreview(QWidget* parent = nullptr);
    void setDefinition(const BoxDefinition& d);
    QSize sizeHint() const override { return {300, 220}; }

protected:
    void paintEvent(QPaintEvent*) override;

private:
    BoxDefinition def_;
};

// "Criar componente" (telas/Imagem 8): identification, pins and symbol,
// behaviour, checks (warnings only) and save / export the package.
class ComponentCreator : public QDialog {
    Q_OBJECT
public:
    // `drawing`: the circuit in the editor, for "Circuito de outros
    // componentes" (may be null).
    ComponentCreator(library::LibraryManager* libs, const Schematic* drawing, QWidget* parent = nullptr);

    enum Behavior { SpiceModel = 0, Digital = 1, Microcontroller = 2, FromCircuit = 3 };
    enum class Preset { ChipPins, BoardPins };

    // Editing a part already in the circuit: "Aplicar no circuito" appears.
    void editPart(const BoxDefinition& d, const QString& name);

    void setDefinition(const BoxDefinition& d);
    BoxDefinition definition() const;
    void fillPins(Preset p);
    void addPin(const QString& name, const QString& function, const QString& target, char side, int number = 0, bool mayFloat = false,
                std::optional<GridPoint> at = std::nullopt);
    // The drawing and the pins of `d`; the rest stays.
    void setSymbol(const BoxDefinition& d);
    void drawSymbol(); // opens the sheet
    // A name of docs/pcb.md, the text of a .kicad_mod, an id, or empty.
    void setFootprint(const std::string& text);
    void setBehavior(Behavior b);
    Behavior behavior() const;
    void setBoardLed(const QString& chipPin); // empty = no LED
    void setRegulator(bool on);
    void setProgram(const QString& path);
    // Modelo SPICE: reads a .lib/.cir and picks one of its .subckt.
    bool openModelFile(const QString& path, QString* error = nullptr);
    // Circuito de outros componentes: the labels of the drawing become pins.
    bool useDrawing(QString* error = nullptr);

    std::vector<BoxCheckItem> checks() const;
    struct TestResult {
        bool ran = false;
        bool ok = false;
        int toggles = 0;
        QString message;
    };
    // "Rodar o teste do D13": loads the blink program of the basic library,
    // powers the part and checks that the pin of PB5 alternates.
    TestResult runTest();
    const TestResult& lastTest() const { return test_; }

    library::ComponentDef makeComponent() const;
    bool save(QString* error = nullptr, QString* savedId = nullptr);
    bool exportPackage(const QString& zipPath, QString* error = nullptr);

    QLineEdit* nameEdit() const { return name_; }
    QLineEdit* authorEdit() const { return author_; }
    QTableWidget* pinTable() const { return pins_; }
    QLabel* trademarkWarning() const { return trademark_; }
    QComboBox* saveInBox() const { return saveIn_; }
    QPushButton* testButton() const { return testButton_; }

signals:
    void saved(const QString& id);
    // Edit mode: the new definition for the part in the circuit.
    void applied(const simc::BoxDefinition& d, const QString& name);

private:
    void buildUi();
    QWidget* buildIdentity();
    QWidget* buildPins();
    QWidget* buildBehavior();
    void buildFootprint(QVBoxLayout* l);
    void fillFootprints();
    void makeFootprintHere();
    void setTargetCell(int row, const QString& target);
    QStringList targetChoices() const;
    void refresh();
    void refreshTrademark();
    QString pinNameFor(const QString& chipPin) const;
    std::string currentChip() const;
    QString testPin() const; // the pin the chip's example program blinks
    void fillLedPins();
    void fillLedKinds();
    void chipChanged();
    void chipTexts(); // labels that depend on the chip (supply, ADC, clock)

    library::LibraryManager* libs_;
    const Schematic* drawing_;
    bool updating_ = false;
    OwnFootprints own_;
    std::string footprint_; // id on the boards
    std::map<std::string, std::string> footprintPins_;
    bool ownSymbol_ = false, showPinNames_ = true, showPinNumbers_ = true;
    std::vector<SymbolStroke> strokes_;

    QLineEdit* name_ = nullptr;
    QLineEdit* author_ = nullptr;
    QLineEdit* version_ = nullptr;
    QComboBox* license_ = nullptr;
    QLabel* trademark_ = nullptr;
    QLabel* crumb_ = nullptr;
    QLineEdit* title_ = nullptr;
    QLineEdit* subtitle_ = nullptr;
    BoxPreview* preview_ = nullptr;
    QPushButton* backToBox_ = nullptr;
    QWidget* boxTexts_ = nullptr;
    QLabel* symbolHint_ = nullptr;
    QComboBox* footprintBox_ = nullptr;
    FootprintView* footprintView_ = nullptr;
    QLabel* footprintNote_ = nullptr;
    QTableWidget* pins_ = nullptr;
    QButtonGroup* behaviors_ = nullptr;
    QStackedWidget* pages_ = nullptr;
    // Microcontroller
    QComboBox* chip_ = nullptr;
    ValueEdit* clock_ = nullptr;
    QLabel* program_ = nullptr;
    QString programPath_;
    int lowFuse_ = -1;     // set in the properties panel; kept while the chip is the same
    std::string fuseChip_;
    QCheckBox* led_ = nullptr;
    QComboBox* ledPin_ = nullptr;
    QComboBox* ledKind_ = nullptr;
    QCheckBox* regulator_ = nullptr;
    QCheckBox* adc_ = nullptr;
    // .subckt (from a file or from the drawing)
    QLabel* modelInfo_ = nullptr;
    QComboBox* subckt_ = nullptr;
    QCheckBox* vendor_ = nullptr;
    QLabel* drawingInfo_ = nullptr;
    QLabel* digitalNote_ = nullptr;
    std::vector<std::pair<std::string, std::string>> subckts_; // name -> text
    std::string modelName_, modelText_;
    // Checks
    QLabel* checks_ = nullptr;
    QLabel* testInfo_ = nullptr;
    QPushButton* testButton_ = nullptr;
    QLabel* testResult_ = nullptr;
    QComboBox* saveIn_ = nullptr;
    QPushButton* applyButton_ = nullptr;
    TestResult test_;
};

} // namespace simc::ui
