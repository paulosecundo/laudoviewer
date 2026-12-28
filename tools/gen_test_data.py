#!/usr/bin/env python3
"""Gera exames DICOM sintéticos (TC, RM, RX, US, MG) para testar o Natila Dicom Viewer.

Uso:  python tools/gen_test_data.py testdata
Requer: pip install pydicom numpy
Opcional: dcmcjpeg / dcmcjpls / dcmcrle (DCMTK) no PATH para gerar versões comprimidas.
"""
import shutil
import subprocess
import sys
from pathlib import Path

import numpy as np
from pydicom.dataset import Dataset, FileMetaDataset
from pydicom.uid import ExplicitVRLittleEndian, generate_uid

CT, MR, CR, US, MG = ("1.2.840.10008.5.1.4.1.1.2", "1.2.840.10008.5.1.4.1.1.4",
                      "1.2.840.10008.5.1.4.1.1.1", "1.2.840.10008.5.1.4.1.1.6.1",
                      "1.2.840.10008.5.1.4.1.1.1.2")


def base(sop_class, modality, study, series_uid, series_no, desc, patient):
    ds = Dataset()
    ds.file_meta = FileMetaDataset()
    ds.file_meta.MediaStorageSOPClassUID = sop_class
    ds.SOPInstanceUID = generate_uid()
    ds.file_meta.MediaStorageSOPInstanceUID = ds.SOPInstanceUID
    ds.file_meta.TransferSyntaxUID = ExplicitVRLittleEndian
    ds.SOPClassUID = sop_class
    ds.SpecificCharacterSet = "ISO_IR 100"
    ds.PatientName, ds.PatientID, ds.PatientBirthDate, ds.PatientSex = patient
    ds.StudyInstanceUID, ds.StudyDate, ds.StudyTime, ds.StudyDescription = study
    ds.InstitutionName = "Clínica Teste"
    ds.Modality = modality
    ds.SeriesInstanceUID = series_uid
    ds.SeriesNumber = series_no
    ds.SeriesDescription = desc
    return ds


def set_pixels(ds, arr, signed=False, bits=12):
    ds.Rows, ds.Columns = arr.shape[-2], arr.shape[-1]
    ds.SamplesPerPixel = 1
    ds.PhotometricInterpretation = ds.get("PhotometricInterpretation", "MONOCHROME2")
    ds.BitsAllocated, ds.BitsStored, ds.HighBit = 16, bits, bits - 1
    ds.PixelRepresentation = 1 if signed else 0
    ds.PixelData = arr.astype(np.int16 if signed else np.uint16).tobytes()


def save(ds, path):
    path.parent.mkdir(parents=True, exist_ok=True)
    ds.save_as(path, enforce_file_format=True)


def ct_series(out, study, patient, folder="ct", nodule_r=6, z0=0.0, n=60):
    uid, frame = generate_uid(), generate_uid()
    size = 256
    yy, xx = np.mgrid[0:size, 0:size]
    for i in range(n):
        z = z0 + i * 2.5
        img = np.full((size, size), -1000, np.int32)
        body = ((xx - 128) / 110) ** 2 + ((yy - 128) / 85) ** 2 < 1
        img[body] = 40
        for cx in (85, 171):  # "pulmões"
            img[((xx - cx) / 32) ** 2 + ((yy - 120) / 50) ** 2 < 1] = -850
        img[((xx - 128) ** 2 + (yy - 185) ** 2) < 14 ** 2] = 900   # vértebra
        r = 10 + 6 * np.sin(i / n * np.pi)                         # "aorta"
        img[((xx - 140) ** 2 + (yy - 150) ** 2) < r ** 2] = 250
        if 25 < i < 35:                                            # nódulo
            img[((xx - 80) ** 2 + (yy - 110) ** 2) < nodule_r ** 2] = 30
        img += np.random.default_rng(i).normal(0, 8, img.shape).astype(np.int32)
        ds = base(CT, "CT", study, uid, 2, "Tórax axial 2.5mm", patient)
        ds.FrameOfReferenceUID = frame
        ds.InstanceNumber = i + 1
        ds.ImagePositionPatient = [-128 * 0.7, -128 * 0.7, -z]
        ds.ImageOrientationPatient = [1, 0, 0, 0, 1, 0]
        ds.SliceLocation = -z
        ds.PixelSpacing, ds.SliceThickness = [0.7, 0.7], 2.5
        ds.RescaleIntercept, ds.RescaleSlope = -1024, 1
        ds.WindowCenter, ds.WindowWidth = 40, 400
        set_pixels(ds, np.clip(img + 1024, 0, 4095))
        save(ds, out / folder / f"ct_{i:03d}.dcm")


def mr_series(out, study, patient):
    uid = generate_uid()
    size = 256
    yy, xx = np.mgrid[0:size, 0:size]
    for i in range(20):
        img = np.zeros((size, size))
        head = ((xx - 128) / 95) ** 2 + ((yy - 128) / 115) ** 2
        img[head < 1] = 300
        img[head < 0.85] = 600
        img[((xx - 128) / 15) ** 2 + ((yy - 120) / 35) ** 2 < 1] = 1400  # ventrículos (T2)
        img += np.random.default_rng(100 + i).normal(0, 15, img.shape)
        ds = base(MR, "MR", study, uid, 3, "Crânio T2 axial", patient)
        ds.FrameOfReferenceUID = generate_uid()
        ds.InstanceNumber = i + 1
        ds.ImagePositionPatient = [-115, -115, i * 5.0]
        ds.ImageOrientationPatient = [1, 0, 0, 0, 1, 0]
        ds.PixelSpacing, ds.SliceThickness = [0.9, 0.9], 5
        set_pixels(ds, np.clip(img, 0, 4095))
        save(ds, out / "mr" / f"mr_{i:03d}.dcm")


def cr_image(out, study, patient):
    size = (600, 500)
    yy, xx = np.mgrid[0:size[0], 0:size[1]]
    img = np.full(size, 3500.0)                                 # MONOCHROME1: alto = escuro
    img[((xx - 250) / 230) ** 2 + ((yy - 300) / 280) ** 2 < 1] = 2200
    for cx in (160, 340):
        img[((xx - cx) / 75) ** 2 + ((yy - 280) / 170) ** 2 < 1] = 3000
    img[(abs(xx - 250) < 18) & (yy > 60)] = 900                 # coluna
    img += np.random.default_rng(7).normal(0, 20, img.shape)
    ds = base(CR, "CR", study, generate_uid(), 4, "Tórax PA", patient)
    ds.PhotometricInterpretation = "MONOCHROME1"
    ds.ImagerPixelSpacing = [0.7, 0.7]
    ds.PatientOrientation = ["L", "F"]
    ds.ViewPosition = "PA"
    ds.InstanceNumber = 1
    set_pixels(ds, np.clip(img, 0, 4095))
    save(ds, out / "cr" / "cr_torax.dcm")


def us_cine(out, study, patient):
    frames, h, w = 12, 300, 400
    yy, xx = np.mgrid[0:h, 0:w]
    data = np.zeros((frames, h, w, 3), np.uint8)
    rng = np.random.default_rng(3)
    sector = (np.abs(np.arctan2(xx - 200, yy + 20)) < 0.6) & (yy > 20)
    for f in range(frames):
        g = (rng.random((h, w)) * 90 + 40).astype(np.uint8) * sector
        r = 40 + 8 * np.sin(f / frames * 2 * np.pi)
        cyst = ((xx - 200) ** 2 + (yy - 160) ** 2) < r ** 2
        g[cyst] = 5
        data[f, ..., 0] = data[f, ..., 1] = data[f, ..., 2] = g
        flow = ((xx - 260) ** 2 + (yy - 220) ** 2) < 12 ** 2       # Doppler colorido
        data[f][flow] = [200, 30, 30] if f % 2 else [30, 60, 220]
    ds = base(US, "US", study, generate_uid(), 5, "US abdome cine", patient)
    ds.InstanceNumber = 1
    ds.NumberOfFrames = frames
    ds.FrameTime = 50
    ds.Rows, ds.Columns = h, w
    ds.SamplesPerPixel, ds.PhotometricInterpretation, ds.PlanarConfiguration = 3, "RGB", 0
    ds.BitsAllocated, ds.BitsStored, ds.HighBit, ds.PixelRepresentation = 8, 8, 7, 0
    reg = Dataset()
    reg.RegionSpatialFormat = 1
    reg.RegionDataType = 1
    reg.RegionLocationMinX0, reg.RegionLocationMinY0 = 0, 0
    reg.RegionLocationMaxX1, reg.RegionLocationMaxY1 = w - 1, h - 1
    reg.PhysicalUnitsXDirection = reg.PhysicalUnitsYDirection = 3   # cm
    reg.PhysicalDeltaX = reg.PhysicalDeltaY = 0.025                  # 0,25 mm/pixel
    ds.SequenceOfUltrasoundRegions = [reg]
    ds.PixelData = data.tobytes()
    save(ds, out / "us" / "us_cine.dcm")


def mg_images(out, study, patient, folder="mg", nodule=True):
    uid = generate_uid()
    h, w = 1200, 900
    yy, xx = np.mgrid[0:h, 0:w]
    for i, (lat, view) in enumerate([("R", "CC"), ("L", "CC"), ("R", "MLO"), ("L", "MLO")]):
        cx = 0 if lat == "R" else w
        breast = ((xx - cx) / 650) ** 2 + ((yy - 600) / 520) ** 2 < 1
        img = np.full((h, w), 100.0)
        img[breast] = 1800 + np.random.default_rng(i).normal(0, 120, (h, w))[breast]
        if lat == "L" and nodule:
            img[((xx - (w - 300)) ** 2 + (yy - 500) ** 2) < 25 ** 2] = 3200   # nódulo
        ds = base(MG, "MG", study, uid, 6, "Mamografia bilateral", patient)
        ds.InstanceNumber = i + 1
        ds.ImageLaterality, ds.ViewPosition = lat, view
        ds.ImagerPixelSpacing = [0.1, 0.1]
        ds.PatientOrientation = ["A", "R"] if lat == "R" else ["P", "L"]
        ds.WindowCenter, ds.WindowWidth = 2000, 3000
        set_pixels(ds, np.clip(img, 0, 4095))
        save(ds, out / folder / f"mg_{lat}{view}.dcm")


def compress(out):
    for tool, flag, folder in (("dcmcjpeg", "--encode-lossless-sv1", "jpeg"),
                               ("dcmcjpls", "--encode-lossless", "jpls"),
                               ("dcmcrle", "", "rle")):
        if not shutil.which(tool):
            print(f"{tool} não encontrado; pulando {folder}")
            continue
        src = sorted((out / "ct").glob("*.dcm"))[:5]
        for f in src:
            dst = out / f"ct_{folder}" / f.name
            dst.parent.mkdir(parents=True, exist_ok=True)
            subprocess.run([tool] + ([flag] if flag else []) + [str(f), str(dst)], check=True)


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "testdata")
    patient = ("SILVA^JOSÉ DA CONCEIÇÃO", "000123", "19650412", "M")
    study = (generate_uid(), "20261203", "101500", "Exames sintéticos")
    ct_series(out, study, patient)
    mr_series(out, study, patient)
    cr_image(out, study, patient)
    us_cine(out, study, patient)
    maria = ("SOUZA^MARIA", "000456", "19700101", "F")
    mg_images(out, (generate_uid(), "20261201", "090000", "Mamografia"), maria)
    # Exames anteriores dos mesmos pacientes (para o protocolo de comparação)
    ct_series(out, (generate_uid(), "20251110", "143000", "TC tórax (anterior)"), patient,
              folder="ct_anterior", nodule_r=3, z0=-5.0, n=56)
    mg_images(out, (generate_uid(), "20251128", "080000", "Mamografia (anterior)"), maria,
              folder="mg_anterior", nodule=False)
    compress(out)
    print(f"Dados gerados em {out.resolve()}")


if __name__ == "__main__":
    main()
