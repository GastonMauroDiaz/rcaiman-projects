# Generate two TIFF files per raw file: a radiometrically corrected file of four
# bands and a complementary gradients of three bands.

require(rcaiman.registry)
rm(list = ls())

# Get specs
path <- system.file("external/Nikon_Coolpix5700.FCE9_raw.yaml", package = "rcaiman")
my_entry <- read_registry_snapshot(path)
raw <- get_signature(my_entry, "raw")
cygm <- get_band_spec(raw, "cygm")
raw_geometry <- get_geometry_spec(cygm, "simple_method")
raw_radiometry <- get_radiometry_spec(raw_geometry, "photometric_sphere")

# Represent image geometry
ig <- set_internal_geometry(raw$dim, raw_geometry)
d <- direction_image(ig)
w <- area_weight_image(ig, raw_geometry)

files <- dir("sensor_data", pattern = "tif", full.names = TRUE)

for (i in seq_along(files)) {
  path <- files[i]
  metadata <- read.delim(gsub("tif", "tsv", path))
  sensor_data <- read_caim(path)

  # Read and preprocess the image
  caim <- split_cfa(sensor_data, cfa_pattern = cygm$cfa_pattern)

  a <- as.character(metadata$aperture)
  lapply(names(caim), function(x) {
    ff <- trend_surface_image(caim[[x]],
                              raw_radiometry$parameters[[a]][[x]],
                              m = !is.na(ig$off_axis))
    caim[[x]][] <<- apply_flat_field(caim[[x]], ff)[] * raw_radiometry$white_balance[x]

  })

  com <- complementary_gradients(caim, cfa_type = "cygm")

  write_caim(caim, file.path("img_l0/", basename(files[i])), 16)

  write_caim((com + 1) * 10000, file.path("com/", basename(files[i])), 16)

}
