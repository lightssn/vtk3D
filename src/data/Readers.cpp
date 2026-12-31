#include "Readers.h"
#include "foundation/ItkTask.h"
#include <QFileInfo>
#include <algorithm>
#include <array>
#include <cmath>
#include <itkGDCMImageIO.h>
#include <itkGDCMSeriesFileNames.h>
#include <itkImageFileReader.h>
#include <itkImageIOFactory.h>
#include <itkImageSeriesReader.h>
#include <itkMetaDataObject.h>

namespace {
VolumeData validated(itk::ImageBase<3>::Pointer image, const QString &source, const Task &task) {
    task.check();
    if (!image || !image->GetLargestPossibleRegion().GetNumberOfPixels())
        throw std::runtime_error("Empty volume");
    for (unsigned i = 0; i < 3; ++i)
        if (!std::isfinite(image->GetSpacing()[i]) || image->GetSpacing()[i] <= 0)
            throw std::runtime_error("Invalid image spacing");
    image->DisconnectPipeline();
    return {image, source};
}

using Component = itk::IOComponentEnum;

template <class Read> VolumeData readTyped(Component type, Read read) {
    switch (type) {
    case Component::SHORT: return read(short{});
    case Component::USHORT: return read(static_cast<unsigned short>(0));
    case Component::INT: return read(int{});
    case Component::UINT: return read(0u);
    default: return read(0.0f);
    }
}

// Check every decoded slice so that a later rescale cannot overflow the first slice type.
Component seriesComponent(const std::vector<std::string> &files, const Task &task) {
    auto io = itk::GDCMImageIO::New();
    Component type = Component::UNKNOWNCOMPONENTTYPE;
    for (const auto &file : files) {
        task.check();
        io->SetFileName(file);
        io->ReadImageInformation();
        const auto current = io->GetComponentType();
        if (std::trunc(io->GetRescaleSlope()) != io->GetRescaleSlope() ||
            std::trunc(io->GetRescaleIntercept()) != io->GetRescaleIntercept())
            return Component::FLOAT;
        if (type != Component::UNKNOWNCOMPONENTTYPE && type != current)
            return Component::FLOAT;
        type = current;
    }
    return type;
}

QString dicomText(const itk::GDCMImageIO &io, const char *key) {
    std::string value;
    itk::ExposeMetaData(io.GetMetaDataDictionary(), key, value);
    return QString::fromUtf8(value.c_str()).trimmed();
}

bool readGeometry(const itk::GDCMImageIO &io, const char *key, double *values, int count) {
    const auto parts = dicomText(io, key).split(QLatin1Char('\\'));
    if (parts.size() != count) return false;
    for (int i = 0; i < count; ++i) {
        bool ok = false;
        values[i] = parts[i].toDouble(&ok);
        if (!ok || !std::isfinite(values[i])) return false;
    }
    return true;
}

bool hasVolumeGeometry(const std::vector<std::string> &files, DicomSeriesInfo &info, const Task &task) {
    std::array<double, 6> referenceOrientation{};
    std::array<double, 2> referenceSpacing{};
    std::array<double, 3> previous{}, step{};
    std::array<itk::SizeValueType, 2> dimensions{};
    for (std::size_t i = 0; i < files.size(); ++i) {
        task.check();
        auto io = itk::GDCMImageIO::New();
        io->SetFileName(files[i]);
        io->ReadImageInformation();
        if (i == 0) info.description = dicomText(*io, "0008|103e");
        if (dicomText(*io, "0008|0008").contains("LOCALIZER", Qt::CaseInsensitive) ||
            io->GetNumberOfDimensions() < 2 || io->GetDimensions(0) < 2 || io->GetDimensions(1) < 2)
            return false;
        if (files.size() == 1)
            return io->GetNumberOfDimensions() == 3 && io->GetDimensions(2) > 1 &&
                   io->GetSpacing(2) > 0 && std::isfinite(io->GetSpacing(2));

        std::array<double, 6> orientation;
        std::array<double, 2> spacing;
        std::array<double, 3> origin;
        if (!readGeometry(*io, "0020|0037", orientation.data(), 6) ||
            !readGeometry(*io, "0020|0032", origin.data(), 3) ||
            !readGeometry(*io, "0028|0030", spacing.data(), 2) ||
            spacing[0] <= 0 || spacing[1] <= 0)
            return false;
        if (i == 0) {
            referenceOrientation = orientation;
            referenceSpacing = spacing;
            dimensions = {io->GetDimensions(0), io->GetDimensions(1)};
            previous = origin;
            continue;
        }
        const auto close = [](double a, double b) { return std::abs(a - b) < 1e-4; };
        if (!std::equal(orientation.begin(), orientation.end(), referenceOrientation.begin(), close) ||
            !std::equal(spacing.begin(), spacing.end(), referenceSpacing.begin(), close) ||
            io->GetDimensions(0) != dimensions[0] || io->GetDimensions(1) != dimensions[1])
            return false;
        std::array<double, 3> delta;
        for (int axis = 0; axis < 3; ++axis) delta[axis] = origin[axis] - previous[axis];
        if (i == 1) {
            step = delta;
            // 相邻切片只能沿法向平移，定位片和沿牙弓切出的图不能直接堆叠。
            if (std::hypot(step[0], step[1], step[2]) < 1e-4) return false;
            for (int axis = 0; axis <= 3; axis += 3) {
                double shift = 0;
                for (int j = 0; j < 3; ++j) shift += step[j] * orientation[axis + j];
                if (std::abs(shift) > 0.01) return false;
            }
        } else {
            for (int axis = 0; axis < 3; ++axis)
                if (std::abs(delta[axis] - step[axis]) > 0.02) return false;
        }
        previous = origin;
    }
    return !files.empty();
}
} // namespace
VolumeData VolumeReader::read(const QString &path, const Task &task) const {
    const QFileInfo file(path);
    if (!file.isFile())
        throw std::runtime_error("Volume file not found");
    if (file.suffix().compare("raw", Qt::CaseInsensitive) == 0)
        throw std::runtime_error("RAW requires geometry and pixel type: select its MHD header instead");
    task.report(5, "ITK reading volume");
    const auto name = file.absoluteFilePath().toUtf8().toStdString();
    auto io = itk::ImageIOFactory::CreateImageIO(name.c_str(), itk::IOFileModeEnum::ReadMode);
    if (!io) throw std::runtime_error("Unsupported image format");
    io->SetFileName(name);
    io->ReadImageInformation();
    return readTyped(io->GetComponentType(), [&](auto pixel) {
        auto reader = itk::ImageFileReader<itk::Image<decltype(pixel), 3>>::New();
        reader->SetFileName(name);
        updateWithTask(reader.GetPointer(), task);
        return validated(reader->GetOutput(), file.absoluteFilePath(), task);
    });
}
QStringList DicomReader::series(const QString &directory) const {
    auto names = itk::GDCMSeriesFileNames::New();
    names->SetUseSeriesDetails(true);
    names->SetDirectory(directory.toUtf8().constData());
    QStringList result;
    for (const auto &uid : names->GetSeriesUIDs())
        result << QString::fromStdString(uid);
    return result;
}
QList<DicomSeriesInfo> DicomReader::seriesInfo(const QString &directory, const Task &task) const {
    auto names = itk::GDCMSeriesFileNames::New();
    names->SetUseSeriesDetails(true);
    names->SetDirectory(directory.toUtf8().constData());
    QList<DicomSeriesInfo> result;
    for (const auto &uid : names->GetSeriesUIDs()) {
        task.check();
        const auto &files = names->GetFileNames(uid);
        DicomSeriesInfo info{QString::fromStdString(uid), {}, static_cast<int>(files.size())};
        try {
            info.isVolume = hasVolumeGeometry(files, info, task);
        } catch (const itk::ExceptionObject &) {
            // 无法确认几何的序列仍可在取消筛选后查看。
        }
        result.push_back(std::move(info));
    }
    return result;
}
VolumeData DicomReader::read(const QString &directory, const QString &uid, const Task &task) const {
    task.report(5, "ITK scanning DICOM series");
    auto names = itk::GDCMSeriesFileNames::New();
    names->SetUseSeriesDetails(true);
    names->SetDirectory(directory.toUtf8().constData());
    const auto ids = names->GetSeriesUIDs();
    if (ids.empty())
        throw std::runtime_error("No DICOM series found");
    if (uid.isEmpty() && ids.size() != 1)
        throw std::runtime_error("Multiple DICOM series: select a series UID");
    const auto files = names->GetFileNames(uid.isEmpty() ? ids.front() : uid.toStdString());
    auto result = readTyped(seriesComponent(files, task), [&](auto pixel) {
        auto reader = itk::ImageSeriesReader<itk::Image<decltype(pixel), 3>>::New();
        reader->SetImageIO(itk::GDCMImageIO::New());
        reader->SetFileNames(files);
        updateWithTask(reader.GetPointer(), task);
        return validated(reader->GetOutput(), directory, task);
    });
    result.patientCoordinates = true;
    return result;
}
