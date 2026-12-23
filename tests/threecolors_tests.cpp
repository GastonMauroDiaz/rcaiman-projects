// SPDX-License-Identifier: GPL-3.0-or-later

#include "../collectionstylefile.h"
#include "../collectionstyledialog.h"
#include "../histogramdock.h"
#include "../imagelayer.h"
#include "../imagelayerpropertieswidget.h"
#include "../intervalcolordialog.h"
#include "../tiffwriter.h"

#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDebug>
#include <QDoubleSpinBox>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFile>
#include <QGraphicsScene>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

#include <cmath>
#include <limits>

namespace {
bool check(bool condition, const char *message)
{
    if (!condition)
        qCritical() << message;
    return condition;
}

void settle()
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 100) {
        QApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
}

bool chooseIntervalColor(QPushButton *button, bool transparent,
                          const QColor &color = QColor(), bool accept = true,
                          const QString &screenshot = QString())
{
    bool opened = false;
    QTimer::singleShot(0, [&]() {
        auto *dialog = qobject_cast<IntervalColorDialog*>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        opened = true;
        auto *picker = dialog->findChild<QColorDialog*>("IntervalColorPicker");
        if (color.isValid())
            picker->setCurrentColor(color);
        dialog->findChild<QCheckBox*>("IntervalTransparent")->setChecked(transparent);
        if (!screenshot.isEmpty())
            dialog->grab().save(screenshot);
        if (accept)
            dialog->accept();
        else
            dialog->reject();
    });
    button->click();
    return check(opened, "Interval swatches must open the color and transparency selector");
}

template<typename T>
bool renderChecks(RasterData::DataType type)
{
    const T values[] = {0, 9, 10, 15, 20, 21, 30};
    RasterData data;
    data.allocate(7, 1, 2, type);
    auto *pixels = reinterpret_cast<T*>(data.rawData().data());
    for (int i = 0; i < 7; ++i) {
        pixels[i] = values[i];
        pixels[i + 7] = values[6 - i];
    }
    RasterRenderStyle style;
    style.colorRamp = ColorRamp::ThreeColors;
    style.manualRangeEnabled = true;
    style.manualMin = 10;
    style.manualMax = 20;
    RasterRenderer renderer;
    const QImage reference = renderer.render(data, style);
    for (int i = 0; i < 7; ++i) {
        const QRgb expected = i < 2 ? qRgb(0, 114, 178)
            : i > 4 ? qRgb(230, 159, 0) : qRgb(217, 217, 217);
        if (!check(reference.pixel(i, 0) == expected,
                   "Three colors must use raw values and inclusive thresholds"))
            return false;
    }
    style.stretchMode = StretchMode::Gamma;
    style.gamma = 4;
    style.trimPercent = 49;
    if (!check(renderer.render(data, style) == reference,
               "Gamma and tail trim must not alter manual threshold classification"))
        return false;
    style.band = 1;
    const QImage reversed = renderer.render(data, style);
    for (int i = 0; i < 7; ++i)
        if (!check(reversed.pixel(i, 0) == reference.pixel(6 - i, 0),
                   "Three colors must classify the selected band"))
            return false;
    style.band = 0;
    style.manualRangeEnabled = false;
    style.trimPercent = 25;
    if (!check(renderer.render(data, style) == reference,
               "Automatic thresholds must use the existing tail-trim range"))
        return false;
    style.manualRangeEnabled = true;
    style.manualMin = 15;
    style.manualMax = 15;
    const QImage equal = renderer.render(data, style);
    return check(equal.pixel(2, 0) == style.belowRangeColor.rgb()
                 && equal.pixel(3, 0) == style.withinRangeColor.rgb()
                 && equal.pixel(4, 0) == style.aboveRangeColor.rgb(),
                 "Coincident thresholds must classify only the exact value as intermediate");
}

bool missingValueChecks()
{
    RasterData data;
    data.allocate(5, 1, 1, RasterData::DataType::Float64);
    auto *pixels = reinterpret_cast<double*>(data.rawData().data());
    pixels[0] = std::numeric_limits<double>::quiet_NaN();
    pixels[1] = std::numeric_limits<double>::infinity();
    pixels[2] = -std::numeric_limits<double>::infinity();
    pixels[3] = -2;
    pixels[4] = 0;
    RasterRenderStyle style;
    style.colorRamp = ColorRamp::ThreeColors;
    style.manualRangeEnabled = true;
    style.manualMin = -1;
    style.manualMax = 1;
    RasterRenderer renderer;
    const QImage image = renderer.render(data, style);
    return check(qAlpha(image.pixel(0, 0)) == 0 && qAlpha(image.pixel(1, 0)) == 0
                 && qAlpha(image.pixel(2, 0)) == 0
                 && image.pixel(3, 0) == style.belowRangeColor.rgb()
                 && image.pixel(4, 0) == style.withinRangeColor.rgb(),
                 "Missing values must be transparent, but zero and negative data must be classified");
}

bool transparencyChecks()
{
    RasterData data;
    data.allocate(5, 1, 1, RasterData::DataType::UInt8);
    const quint8 values[] = {0, 10, 15, 20, 30};
    for (int i = 0; i < 5; ++i)
        data.rawData()[i] = static_cast<char>(values[i]);
    const QByteArray original = data.rawData();
    RasterRenderStyle style;
    style.colorRamp = ColorRamp::ThreeColors;
    style.manualRangeEnabled = true;
    style.manualMin = 10;
    style.manualMax = 20;
    RasterRenderer renderer;
    for (int transparent = 0; transparent < 3; ++transparent) {
        auto next = style;
        QColor *colors[] = {&next.belowRangeColor, &next.withinRangeColor, &next.aboveRangeColor};
        colors[transparent]->setAlpha(0);
        const QImage image = renderer.render(data, next);
        QImage composite(image.size(), QImage::Format_ARGB32_Premultiplied);
        composite.fill(Qt::cyan);
        QPainter painter(&composite);
        painter.drawImage(QPoint(), image);
        painter.end();
        for (int i = 0; i < 5; ++i) {
            const int interval = i == 0 ? 0 : i == 4 ? 2 : 1;
            if (!check(qAlpha(image.pixel(i, 0)) == (interval == transparent ? 0 : 255)
                       && composite.pixel(i, 0) == (interval == transparent
                            ? QColor(Qt::cyan).rgb() : colors[interval]->rgb()),
                       "Transparent intervals must reveal the image below without changing other classes"))
                return false;
        }
    }
    IntervalColorDialog dialog(QColor(34, 51, 68, 0));
    auto *transparent = dialog.findChild<QCheckBox*>("IntervalTransparent");
    auto *picker = dialog.findChild<QColorDialog*>("IntervalColorPicker");
    if (!check(transparent->isChecked() && !picker->isEnabled()
               && dialog.selectedColor() == QColor(34, 51, 68, 0),
               "A transparent interval must reopen with its original RGB color retained"))
        return false;
    transparent->setChecked(false);
    if (!check(picker->isEnabled() && dialog.selectedColor() == QColor("#223344"),
               "Turning transparency off must recover the original opaque color"))
        return false;
    transparent->setChecked(true);
    return check(dialog.selectedColor() == QColor(34, 51, 68, 0) && data.rawData() == original,
                 "Transparency toggles must not discard the color or modify source pixels");
}

bool persistenceChecks()
{
    QTemporaryDir directory;
    CollectionStyleData style;
    style.kind = CollectionStyleData::Kind::Image;
    auto &render = style.imageStyle.render;
    render.colorRamp = ColorRamp::ThreeColors;
    render.band = 2;
    render.manualRangeEnabled = true;
    render.manualMin = 4297.16171612345;
    render.manualMax = 16866.35973612345;
    render.belowRangeColor = QColor("#112233");
    render.belowRangeColor.setAlpha(0);
    render.withinRangeColor = QColor("#aabbcc");
    render.aboveRangeColor = QColor("#dd8800");
    render.aboveRangeColor.setAlpha(0);
    if (!directory.isValid() || !CollectionStyleFile::save(directory.path(), style))
        return false;
    const auto restored = CollectionStyleFile::load(directory.path()).imageStyle.render;
    if (!check(restored.colorRamp == render.colorRamp && restored.band == render.band
               && restored.manualRangeEnabled && restored.manualMin == render.manualMin
               && restored.manualMax == render.manualMax
               && restored.belowRangeColor == render.belowRangeColor
               && restored.withinRangeColor == render.withinRangeColor
               && restored.aboveRangeColor == render.aboveRangeColor,
               "Collection styles must preserve thresholds without rounding and all three colors"))
        return false;
    QFile file(CollectionStyleFile::filePath(directory.path()));
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write("layer: image\nramp: three_colors\nbelow_range_color: invalid\n"
               "within_range_color: #d9d9d9\nabove_range_color: #e69f00\n");
    file.close();
    const auto defaults = CollectionStyleFile::load(directory.path()).imageStyle.render;
    return check(defaults.belowRangeColor == QColor("#0072b2")
                 && defaults.withinRangeColor == QColor("#d9d9d9")
                 && defaults.aboveRangeColor == QColor("#e69f00"),
                 "Missing or invalid palette entries must retain accessible defaults");
}

bool collectionEditorChecks()
{
    QTemporaryDir directory;
    Collection collection;
    collection.dirPath = directory.path();
    collection.dirName = "gradients";
    collection.collectionClass = "processed_image_collection";
    CollectionStyleData data;
    data.kind = CollectionStyleData::Kind::Image;
    auto &render = data.imageStyle.render;
    render.colorRamp = ColorRamp::Gray;
    render.manualRangeEnabled = true;
    render.manualMin = 4297.161716;
    render.manualMax = 16866.359736;
    render.gamma = 2.8;
    render.belowRangeColor.setAlpha(0);
    render.stretchMode = StretchMode::Gamma;
    if (!CollectionStyleFile::save(directory.path(), data))
        return false;
    {
        CollectionStyleDialog dialog(collection);
        auto *manual = dialog.findChild<QCheckBox*>("CollectionManualRange");
        auto *min = dialog.findChild<QDoubleSpinBox*>("CollectionManualMin");
        auto *max = dialog.findChild<QDoubleSpinBox*>("CollectionManualMax");
        if (!check(manual->isChecked() && min->isEnabled() && max->isEnabled()
                   && min->value() == render.manualMin && max->value() == render.manualMax,
                   "Collection editor must expose existing manual stretching limits"))
            return false;
        dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click();
    }
    auto saved = CollectionStyleFile::load(directory.path()).imageStyle.render;
    if (!check(saved.manualRangeEnabled && saved.manualMin == render.manualMin
               && saved.manualMax == render.manualMax && saved.gamma == render.gamma
               && saved.belowRangeColor == render.belowRangeColor,
               "Saving a continuous style must not erase manual stretching"))
        return false;
    {
        CollectionStyleDialog dialog(collection);
        auto *ramp = dialog.findChild<QComboBox*>("CollectionColorRamp");
        ramp->setCurrentIndex(ramp->findData(static_cast<int>(ColorRamp::ThreeColors)));
        dialog.findChild<QDoubleSpinBox*>("CollectionManualMin")->setValue(5000);
        dialog.findChild<QDoubleSpinBox*>("CollectionManualMax")->setValue(12000);
        if (!chooseIntervalColor(dialog.findChild<QPushButton*>("CollectionAboveRangeColor"), true))
            return false;
        dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click();
    }
    saved = CollectionStyleFile::load(directory.path()).imageStyle.render;
    return check(saved.colorRamp == ColorRamp::ThreeColors && saved.manualRangeEnabled
                 && saved.manualMin == 5000 && saved.manualMax == 12000
                 && saved.belowRangeColor == QColor(0, 114, 178, 0)
                 && saved.withinRangeColor == QColor("#d9d9d9")
                 && saved.aboveRangeColor == QColor(230, 159, 0, 0),
                 "Collection editor must save Three colors, its limits, and its palette");
}

void mouse(QWidget *widget, QEvent::Type type, QPoint pos,
           Qt::MouseButton button, Qt::MouseButtons buttons)
{
    QMouseEvent event(type, QPointF(pos), QPointF(widget->mapToGlobal(pos)),
                      button, buttons, Qt::NoModifier);
    QApplication::sendEvent(widget, &event);
}

bool dragHandle(HistogramWidget *histogram, bool maximum, int delta)
{
    QVector<QVector<int>> groups;
    const int y = histogram->height() / 2;
    for (int x = 0; x < histogram->width(); ++x) {
        mouse(histogram, QEvent::MouseMove, QPoint(x, y), Qt::NoButton, Qt::NoButton);
        if (histogram->cursor().shape() != Qt::SizeHorCursor)
            continue;
        if (groups.isEmpty() || groups.last().last() != x - 1)
            groups.append(QVector<int>{});
        groups.last().append(x);
    }
    if (!check(groups.size() == 2, "Both histogram threshold handles must remain discoverable"))
        return false;
    const auto &group = groups[maximum ? 1 : 0];
    const QPoint from(group[group.size() / 2], y);
    const QPoint to = from + QPoint(delta, 0);
    mouse(histogram, QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
    mouse(histogram, QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
    mouse(histogram, QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
    settle();
    return true;
}

bool widgetChecks(const QString &screenshot)
{
    QTemporaryDir directory;
    RasterData data;
    data.allocate(101, 2, 1, RasterData::DataType::UInt16);
    auto *pixels = reinterpret_cast<quint16*>(data.rawData().data());
    for (int i = 0; i < 202; ++i)
        pixels[i] = i % 101;
    const QString path = directory.filePath("gradient.tif");
    if (!TiffWriter::write(path, data))
        return false;
    QGraphicsScene scene;
    ImageLayer layer(path);
    layer.buildItems(&scene);
    ImageLayerStyle style = layer.style();
    style.render.stretchMode = StretchMode::Gamma;
    style.render.gamma = 3.5;
    layer.setStyle(style);
    QWidget panel;
    auto *layout = new QVBoxLayout(&panel);
    auto *properties = new ImageLayerPropertiesWidget(&panel);
    auto *histogram = new HistogramWidget(&panel);
    layout->addWidget(properties);
    layout->addWidget(histogram);
    properties->setLayer(&layer);
    QObject::connect(&layer, &Layer::styleChanged, histogram,
                     [&]() { histogram->setLayer(&layer); });
    auto *ramp = properties->findChild<QComboBox*>("ImageColorRamp");
    auto *mode = properties->findChild<QComboBox*>("ImageRenderMode");
    auto *stretch = properties->findChild<QComboBox*>("ImageStretchMode");
    auto *manual = properties->findChild<QCheckBox*>("ImageManualRange");
    auto *min = properties->findChild<QDoubleSpinBox*>("ImageManualMin");
    auto *max = properties->findChild<QDoubleSpinBox*>("ImageManualMax");
    auto *below = properties->findChild<QPushButton*>("BelowRangeColor");
    ramp->setCurrentIndex(ramp->findData(static_cast<int>(ColorRamp::ThreeColors)));
    manual->setChecked(true);
    min->setValue(25);
    max->setValue(75);
    histogram->setLayer(&layer);
    panel.resize(320, 680);
    panel.show();
    settle();
    if (!check(manual->isVisible() && min->isEnabled() && max->isEnabled()
               && below->isVisible() && !stretch->isEnabled()
               && layer.style().render.gamma == 3.5,
               "Three colors must retain Manual range and disable only irrelevant enhancements"))
        return false;
    if (!dragHandle(histogram, false, 25))
        return false;
    if (!check(layer.style().render.manualMin > 25 && layer.style().render.manualMax == 75
               && std::abs(min->value() - layer.style().render.manualMin) < 1e-6,
               "Dragging the lower threshold must update its numeric field"))
        return false;
    if (!dragHandle(histogram, true, -25))
        return false;
    if (!check(layer.style().render.manualMax < 75
               && std::abs(max->value() - layer.style().render.manualMax) < 1e-6,
               "Dragging the upper threshold must update its numeric field"))
        return false;
    min->setValue(45.5);
    max->setValue(55.5);
    settle();
    const auto rendered = layer.renderer().render(layer.rasterData(), layer.style().render);
    if (!check(rendered.pixel(45, 0) == QColor("#0072b2").rgb()
               && rendered.pixel(50, 0) == QColor("#d9d9d9").rgb()
               && rendered.pixel(56, 0) == QColor("#e69f00").rgb(),
               "Numeric threshold edits must update the displayed classification"))
        return false;
    if (!screenshot.isEmpty())
        panel.grab().save(screenshot);
    if (!chooseIntervalColor(below, false, QColor("#223344")))
        return false;
    if (!check(layer.style().render.belowRangeColor == QColor("#223344")
               && layer.renderer().render(layer.rasterData(), layer.style().render).pixel(0, 0)
                    == QColor("#223344").rgb(),
               "Color swatches must edit the corresponding interval and refresh the image"))
        return false;
    if (!chooseIntervalColor(below, true, QColor(), true,
                             screenshot.isEmpty() ? QString() : screenshot + ".dialog.png"))
        return false;
    const QImage swatch = below->icon().pixmap(below->iconSize()).toImage();
    bool light = false;
    bool dark = false;
    for (int y = 0; y < swatch.height(); ++y) {
        for (int x = 0; x < swatch.width(); ++x) {
            light = light || swatch.pixelColor(x, y) == QColor(240, 240, 240);
            dark = dark || swatch.pixelColor(x, y) == QColor(160, 160, 160);
        }
    }
    if (!check(layer.style().render.belowRangeColor == QColor(34, 51, 68, 0)
               && qAlpha(layer.renderer().render(layer.rasterData(), layer.style().render).pixel(0, 0)) == 0
               && light && dark && below->toolTip().contains("Transparent"),
               "Transparent intervals must refresh the raster and show a checkerboard swatch"))
        return false;
    if (!screenshot.isEmpty())
        panel.grab().save(screenshot + ".transparent.png");
    if (!chooseIntervalColor(below, false, QColor("#ff0000"), false)
        || !check(layer.style().render.belowRangeColor == QColor(34, 51, 68, 0),
                  "Cancelling the selector must leave transparency and the remembered color unchanged"))
        return false;
    if (!chooseIntervalColor(below, false)
        || !check(layer.style().render.belowRangeColor == QColor("#223344"),
                  "Disabling transparency must restore the selected opaque color"))
        return false;
    mode->setCurrentIndex(mode->findData(static_cast<int>(RasterRenderMode::Rgb)));
    if (!check(below->isHidden() || !below->isVisible(),
               "Three-color swatches must not appear in RGB mode"))
        return false;
    mode->setCurrentIndex(mode->findData(static_cast<int>(RasterRenderMode::SingleBand)));
    ramp->setCurrentIndex(ramp->findData(static_cast<int>(ColorRamp::Gray)));
    if (!check(stretch->isEnabled() && !below->isVisible()
               && layer.style().render.stretchMode == StretchMode::Gamma
               && layer.style().render.gamma == 3.5,
               "Switching back to a continuous ramp must restore existing gamma controls"))
        return false;
    ramp->setCurrentIndex(ramp->findData(static_cast<int>(ColorRamp::Categorical)));
    return check(!manual->isVisible() && !min->isVisible(),
                 "Categorical display must retain its existing control visibility");
}
}

int runThreeColorsTests(int argc, char *argv[])
{
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    app.setFont(QFont("Segoe UI", 9));
    if (!renderChecks<quint8>(RasterData::DataType::UInt8)
        || !renderChecks<quint16>(RasterData::DataType::UInt16)
        || !renderChecks<qint16>(RasterData::DataType::Int16)
        || !renderChecks<quint32>(RasterData::DataType::UInt32)
        || !renderChecks<qint32>(RasterData::DataType::Int32)
        || !renderChecks<float>(RasterData::DataType::Float32)
        || !renderChecks<double>(RasterData::DataType::Float64)
        || !check(missingValueChecks(), "Missing-value checks failed")
        || !check(transparencyChecks(), "Interval transparency checks failed")
        || !check(persistenceChecks(), "Style persistence checks failed")
        || !check(collectionEditorChecks(), "Collection style editor checks failed")
        || !check(widgetChecks(argc > 2 ? QString::fromLocal8Bit(argv[2]) : QString()),
                  "Widget and histogram checks failed")) {
        return 1;
    }
    qInfo() << "Three colors rendering, persistence, and histogram checks passed";
    return 0;
}
