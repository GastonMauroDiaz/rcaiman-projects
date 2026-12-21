require(rcaiman.registry.data)
rm(list = ls())

# Get specs
my_entry <- entry_Nikon_D610.Nikkor_8mm.CIEFAP
raw <- get_signature(my_entry, "raw")
bayer <- get_band_spec(raw, "bayer")
raw_geometry <- get_geometry_spec(bayer, "simple_method")
raw_radiometry <- get_radiometry_spec(raw_geometry, "crosscalibration")

# Represent image geometry
g <- set_internal_geometry(raw$dim, raw_geometry)
d <- direction_image(g)
w <- area_weight_image(g, raw_geometry)

writeRaster(d,  "geometry/geometry.tif", overwrite = TRUE)
