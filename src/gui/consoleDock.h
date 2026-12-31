#pragma once

#include "ui_mainWindow.h"
#include <QDockWidget>

inline QDockWidget *setupConsoleDock(Ui::MainWindow *ui)
{
    // Limit the dock area to the input column so the map keeps its full height.
    auto *host = new QMainWindow();
    ui->MapSplitter->insertWidget(0, host);
    host->setCentralWidget(ui->InputsSplitter);

    auto *dock = new QDockWidget(QMainWindow::tr("Console Output"), host);
    dock->setAllowedAreas(Qt::BottomDockWidgetArea);
    dock->setWidget(ui->consoleTextEdit);
    host->addDockWidget(Qt::BottomDockWidgetArea, dock);
    host->resizeDocks({dock}, {150}, Qt::Vertical);

    QObject::connect(ui->enableConsoleOutputAction, &QAction::triggered, dock, &QWidget::setVisible);
    QObject::connect(dock, &QDockWidget::visibilityChanged, ui->enableConsoleOutputAction, &QAction::setChecked);
    return dock;
}
