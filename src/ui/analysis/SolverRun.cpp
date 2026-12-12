#include "ui/analysis/SolverRun.h"

#include "analysis/SolverInput.h"
#include "ui/FileIo.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <exception>
#include <string_view>
#include <utility>

namespace necwb::ui {

SolverRun::SolverRun(QObject* parent)
    : QObject(parent)
{
    runner_ = new SolverProcessRunner(this);
    connect(runner_, &SolverProcessRunner::started, this, &SolverRun::started);
    connect(runner_, &SolverProcessRunner::outputReady, this, &SolverRun::outputReady);
    connect(runner_, &SolverProcessRunner::finished, this,
        [this](SolverProcessResult result) { complete(std::move(result)); });
}

auto SolverRun::prepare(SolverRunRequest request) -> SolverRunPrepared
{
    if (runner_->isRunning()) return {SolverRunPreparation::FileError, {}, {}};
    request_ = std::move(request);
    prepared_ = false;
    const QDir directory(request_.directory);
    const auto backend = request_.backendId.toStdString();
    if ((request_.authoredSource
            && !writeFile(directory.filePath(QStringLiteral("model.source.nec")),
                QByteArray::fromStdString(*request_.authoredSource)))
        || !writeFile(directory.filePath(QStringLiteral("model.nec")),
            QByteArray::fromStdString(
                analysis::formatSolverInputForBackend(request_.solverDeck, backend)))) {
        return {SolverRunPreparation::FileError, {}, {}};
    }
    try {
        command_ = analysis::buildSolverCommand(
            backend, request_.executable.toStdString(), "model.nec", "model.out");
    } catch (const std::exception& error) {
        return {SolverRunPreparation::CommandError, QString::fromLocal8Bit(error.what()), {}};
    }
    prepared_ = true;
    return {SolverRunPreparation::Ready, {}, command_};
}

void SolverRun::start()
{
    if (!prepared_ || runner_->isRunning()) return;
    prepared_ = false;
    runner_->start(command_, request_.directory, request_.timeoutSeconds);
}

auto SolverRun::isRunning() const noexcept -> bool
{
    return runner_->isRunning();
}

void SolverRun::cancel()
{
    runner_->cancel();
}

void SolverRun::cancelAndWait()
{
    runner_->cancelAndWait();
}

void SolverRun::complete(SolverProcessResult process)
{
    SolverRunResult result;
    const auto outputPath = QDir(request_.directory).filePath(QStringLiteral("model.out"));
    result.outputBytes = QFileInfo(outputPath).size();
    if (process.status == SolverProcessStatus::Succeeded) {
        QFile output(outputPath);
        if (output.open(QIODevice::ReadOnly)) {
            result.output = output.readAll();
            result.outputRead = true;
            result.outcome = analysis::evaluateSolveOutput(
                std::string_view(result.output.constData(),
                    static_cast<std::size_t>(result.output.size())),
                request_.expectation);
        }
    }
    result.process = std::move(process);
    emit finished(std::move(result));
}

}
