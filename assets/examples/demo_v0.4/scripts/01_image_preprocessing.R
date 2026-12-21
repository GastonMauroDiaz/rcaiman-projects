# Generate several TIFF files per raw file

source("scripts/00_header.R")

export_registry_snapshot(my_entry, "raw", "bayer", "simple_method", NULL,
                         "img_l0/entry_used.yaml")
export_registry_snapshot(my_entry, "raw", "bayer", "simple_method", "crosscalibration",
                         "img_l1/entry_used.yaml")

files <- dir("sensor_data", pattern = "tif", full.names = TRUE)

for (i in seq_along(files)) {
  path <- files[i]
  metadata <- read.delim(gsub("tif", "tsv", path))
  sensor_data <- read_caim(path)

  # Read and preprocess the image
  caim <- split_cfa(sensor_data, cfa_pattern = bayer$cfa_pattern , black_level = metadata$libraw_black)

  a <- which.min(abs(metadata$aperture - as.numeric(names(raw_radiometry$parameters))))
  ff <- flat_field_image(g$off_axis, "simple_polynomial",
                         raw_radiometry$parameters[[a]]$Blue)
  r <- apply_flat_field(caim$Blue, ff)

  com <- complementary_gradients(caim, cfa_type = "bayer")

  write_caim(caim, file.path("img_l0/", basename(files[i])), 16)
  write_caim(r, file.path("img_l1/", basename(files[i])), 16)

  write_caim((com + 1) * 10000, file.path("com/", basename(files[i])), 16)

  write_bin(binarize_with_thr(caim$Blue, 900),
            file.path("saturated_pixels/", basename(files[i])))

}
