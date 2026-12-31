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

#include <QWidget>

class QVBoxLayout;
class QLabel;
class QTableWidget;

namespace simc::library {
class LibraryManager;
}

namespace simc::ui {

class EditorDocument;
class SchematicView;

// Right-hand panel of telas/Imagem 9: properties of the selected
// component, the undo history and the shortcut table.
class PropertiesPanel : public QWidget {
    Q_OBJECT
public:
    PropertiesPanel(EditorDocument* doc, SchematicView* view, QWidget* parent = nullptr);
    // The shortcut table of telas/Imagem 9 (shown in Ajuda → Atalhos).
    static QTableWidget* createShortcutsTable();
    // Gives the panel the libraries, for the datasheet variants.
    void setLibraries(library::LibraryManager* libs);

    // Another open circuit came to the front.
    void setDocument(EditorDocument* doc);

signals:
    // "Salvar na minha biblioteca…" was pressed for this part.
    void saveToLibraryRequested(int partId);
    // "Editar modelo…" (semiconductors).
    void editModelRequested(int partId);
    // Box parts (telas/Imagem 8): open "Criar componente" with this part.
    void editPartRequested(int partId);
    // "Escolher em 3D…": the packages in which it is sold.
    void choose3DRequested(int partId);
    // Another datasheet variant was chosen.
    void variantRequested(int partId, const QString& variantId);

private:
    void scheduleRebuild();
    void rebuild();
    void addNote(int noteId);
    void addEraseMemory(int partId);
    void addClockSource(int partId);

    EditorDocument* doc_;
    SchematicView* view_;
    library::LibraryManager* libs_ = nullptr;
    QWidget* propsHost_ = nullptr;
    QVBoxLayout* propsLayout_ = nullptr;
    bool rebuildPending_ = false;
};

} // namespace simc::ui
