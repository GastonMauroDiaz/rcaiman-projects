// SPDX-License-Identifier: GPL-3.0-or-later

#include "../collectionvalidationdialog.h"

#include <QApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollBar>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>

namespace {
bool check(bool condition, const char *message)
{
    if (!condition)
        qCritical() << message;
    return condition;
}

bool dialogChecks()
{
    CollectionValidationRun run;
    run.collection.dirName = "img_l1";
    run.registryPath = "/registry.yaml";
    run.result = "failed";
    for (int i = 0; i < 60; ++i) {
        CollectionFileValidation file;
        file.preprocessedPath = QString("/img_l1/image_%1.tif").arg(i);
        file.rawPath = QString("/raw_files/image_%1.NEF").arg(i);
        file.baseName = QString("image_%1").arg(i);
        file.status = CollectionFileValidationStatus::Mismatch;
        file.matchedRuleCount = 23;
        file.totalRuleCount = 24;
        run.files.append(file);
    }
    CollectionValidationDialog dialog(run);
    dialog.resize(600, 250);
    dialog.show();
    QApplication::processEvents();
    auto *table = dialog.findChild<QTableWidget*>();
    auto *summary = dialog.findChild<QLabel*>();
    QPushButton *review = nullptr;
    for (auto *button : dialog.findChildren<QPushButton*>())
        if (button->text() == "Review selected image...")
            review = button;
    if (!check(table && summary && review, "Validation controls must exist"))
        return false;
    table->selectRow(28);
    table->verticalScrollBar()->setValue(17);
    table->horizontalScrollBar()->setValue(2);
    const int scroll = table->verticalScrollBar()->value();
    const int horizontal = table->horizontalScrollBar()->value();
    int requests = 0;
    bool requestedPathsMatch = false;
    const auto cancelled = QObject::connect(&dialog, &CollectionValidationDialog::reviewRequested,
        [&](const QString &raw, const QString &registry) {
            ++requests;
            requestedPathsMatch = raw == run.files[28].rawPath && registry == run.registryPath;
        });
    review->click();
    if (!check(requests == 1 && requestedPathsMatch && table->currentRow() == 28 && review->isEnabled()
               && table->item(28, 3)->text() == "Mismatch"
               && table->item(28, 0)->background().style() == Qt::NoBrush,
               "Cancelling a review must not change status, selection or background"))
        return false;
    QObject::disconnect(cancelled);
    auto updated = run;
    updated.files[28].status = CollectionFileValidationStatus::AcceptedReview;
    const auto saved = QObject::connect(&dialog, &CollectionValidationDialog::reviewRequested,
        [&](const QString &, const QString &) { dialog.setRun(updated); });
    review->click();
    if (!check(table->currentRow() == 28 && !review->isEnabled()
               && table->verticalScrollBar()->value() == scroll
               && table->horizontalScrollBar()->value() == horizontal
               && table->item(28, 3)->text() == "Accepted review"
               && table->item(28, 4)->text() == "23/24"
               && summary->text().contains("accepted reviews: 1")
               && summary->text().contains("unresolved problems: 59"),
               "Saved reviews must update status and counters without changing rule counts or table position"))
        return false;
    QObject::disconnect(saved);
    updated.files[28].status = CollectionFileValidationStatus::RejectedReview;
    dialog.setRun(updated);
    if (!check(table->item(28, 3)->text() == "Rejected review"
               && summary->text().contains("rejected reviews: 1")
               && summary->text().contains("failed"),
               "Saved rejections must update status and keep the collection failed"))
        return false;
    for (auto &file : updated.files)
        file.status = CollectionFileValidationStatus::AcceptedReview;
    updated.result = "passed_with_reviews";
    dialog.setRun(updated);
    if (!check(summary->text().contains("passed with reviews")
               && summary->text().contains("unresolved problems: 0"),
               "Resolving every mismatch must update the collection result"))
        return false;
    bool closeNotice = false;
    QTimer::singleShot(0, [&]() {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *message = qobject_cast<QMessageBox*>(widget)) {
                closeNotice = true;
                message->reject();
            }
        }
    });
    dialog.reject();
    QApplication::processEvents();
    return check(!closeNotice, "Closing validation must not ask the user to rerun it manually");
}

bool historyChecks()
{
    QTemporaryDir temporary;
    QDir root(temporary.path());
    if (!temporary.isValid() || !root.mkdir("raw_files") || !root.mkdir("img_l1"))
        return false;
    const QString raw = root.filePath("raw_files/image.NEF");
    if (!QFile::copy(ExifToolService::executablePath(), raw))
        return false;
    QFile image(root.filePath("img_l1/image.tif"));
    if (!image.open(QIODevice::WriteOnly) || image.write("image") < 0)
        return false;
    image.close();
    QList<MetadataObservation> observations;
    QString error;
    if (!ExifToolService::extract({raw}, &observations, &error) || observations.isEmpty())
        return false;
    const auto observed = observations.first();
    const MetadataRule rule = {"rule", observed.group, observed.tag, "Rule", observed.value + "_different"};
    const QString registry = root.filePath("registry.yaml");
    if (!MetadataRegistry::writeDraft(registry, root.path(), {raw}, {rule}, "13.59", &error))
        return false;
    Collection collection;
    collection.dirName = "img_l1";
    collection.dirPath = root.filePath("img_l1");
    collection.collectionClass = "preprocessed_image_collection";
    collection.registry = "registry.yaml";
    CollectionValidationRun run;
    const bool initiallySaved = CollectionValidation::validateAndSave(root.path(), collection, &run, &error);
    if (!initiallySaved)
        qCritical() << error;
    if (!check(initiallySaved
               && run.files.size() == 1
               && run.files.first().status == CollectionFileValidationStatus::Mismatch,
               "Initial mismatches must be saved before opening validation"))
        return false;
    const QDir manifests(root.filePath("registry_validations"));
    const QString original = manifests.entryList({"*.yaml"}, QDir::Files).value(0);
    const QString originalHash = MetadataRegistry::sha256(manifests.filePath(original));
    const MetadataRuleDecision decision = {rule, observed.group, observed.tag, observed.value, false, true};
    const QString review = root.filePath("registry_reviews/review.yaml");
    if (!MetadataRegistry::writeReview(review, root.path(), raw, registry, "13.59", {decision}, true, &error)
        || !CollectionValidation::validateAndSave(root.path(), collection, &run, &error))
        return false;
    const auto report = CollectionValidation::latestReportStatus(root.path(), collection);
    if (!check(run.result == "passed_with_reviews"
               && run.files.first().status == CollectionFileValidationStatus::AcceptedReview
               && run.files.first().matchedRuleCount == 0
               && run.files.first().totalRuleCount == 1
               && report.result == "passed_with_reviews" && !report.stale
               && manifests.entryList({"*.yaml"}, QDir::Files).size() == 2
               && MetadataRegistry::sha256(manifests.filePath(original)) == originalHash,
               "Review refresh must save a new valid result and preserve the original manifest"))
        return false;

    if (!root.rename("registry_validations", "saved_validations"))
        return false;
    QFile blocker(root.filePath("registry_validations"));
    if (!blocker.open(QIODevice::WriteOnly))
        return false;
    blocker.close();
    CollectionValidationRun unchanged;
    unchanged.result = "previous_result";
    const bool saved = CollectionValidation::validateAndSave(root.path(), collection, &unchanged, &error);
    if (!check(!saved && !error.isEmpty() && unchanged.result == "previous_result"
               && QFile::exists(review),
               "Save failures must preserve the previous result and the saved individual review"))
        return false;
    if (!QFile::remove(blocker.fileName()) || !root.rename("saved_validations", "registry_validations"))
        return false;
    if (!MetadataRegistry::writeReview(review, root.path(), raw, registry, "13.59", {decision}, false, &error)
        || !CollectionValidation::validateAndSave(root.path(), collection, &run, &error)
        || !check(run.result == "failed"
                  && run.files.first().status == CollectionFileValidationStatus::RejectedReview,
                  "Rejections must be included in the new manifest"))
        return false;
    QFile changedRegistry(registry);
    if (!changedRegistry.open(QIODevice::Append) || changedRegistry.write("\n# modified\n") < 0)
        return false;
    changedRegistry.close();
    if (!CollectionValidation::validateAndSave(root.path(), collection, &run, &error)
        || !check(run.files.first().status == CollectionFileValidationStatus::Mismatch,
                  "A review for a changed registry must not be reused"))
        return false;
    if (!MetadataRegistry::writeReview(review, root.path(), raw, registry, "13.59", {decision}, true, &error))
        return false;
    QFile changedRaw(raw);
    if (!changedRaw.open(QIODevice::Append) || changedRaw.write("changed") < 0)
        return false;
    changedRaw.close();
    if (!CollectionValidation::validateAndSave(root.path(), collection, &run, &error)
        || !check(run.files.first().status != CollectionFileValidationStatus::AcceptedReview,
                  "A review for a changed RAW must not be reused"))
        return false;

    // Legacy second-resolution dates and new millisecond dates must sort chronologically.
    auto earlier = run;
    earlier.validatedAt = "2099-01-01T10:00:00Z";
    earlier.result = "failed";
    auto later = earlier;
    later.validatedAt = "2099-01-01T10:00:00.500Z";
    later.result = "passed_with_reviews";
    return check(CollectionValidation::writeManifest(manifests.filePath("img_l1_legacy.yaml"), root.path(), earlier, &error)
                 && CollectionValidation::writeManifest(manifests.filePath("img_l1_ms.yaml"), root.path(), later, &error)
                 && CollectionValidation::latestReportStatus(root.path(), collection).result == later.result,
                 "Reports must select the newest validation across both timestamp formats");
}
}

int runCollectionValidationDialogTests(int argc, char *argv[])
{
    QApplication application(argc, argv);
    return dialogChecks() && historyChecks() ? 0 : 1;
}
