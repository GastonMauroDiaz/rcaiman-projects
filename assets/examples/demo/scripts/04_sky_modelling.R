# Fit cie sky model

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
g <- set_internal_geometry(raw$dim, raw_geometry)
d <- direction_image(g)
w <- area_weight_image(g, raw_geometry)

files <- dir("img_l0/", pattern = "tif", full.names = TRUE)

for (i in seq_along(files)) {
  r <- read_caim(files[i])$Cyan

  samples <- read_points(file.path("sparse_sky_points/", gsub("tif", "csv", basename(files[i]))))
  sun_angles <- read_points(file.path("sun_mark/", gsub("tif", "csv", basename(files[i]))))

  # Fit cie model
  rr <- calc_relative_radiance(samples, "Cyan")
  model <- fit_cie_model(rr, sun_angles, optim_zenith_dn = TRUE, parallel = TRUE)
  # plot(model$relative_radiance$sky_points$relative_radiance,
  #      model$relative_radiance$sky_points$pred)
  # abline(0, 1)

  sky <- cie_image(d, model$sun_angles, model$coef) * model$relative_radiance$zenith_dn
  names(sky) <- "above_canopy_dn"

  model <- optimize_sun_angles(
    model,
    method_sun = "BFGS",
    max_iter = 3,
    tol_angle = 0.1,
    max_no_improve = 3,
    n_starts = 10,
    start_radius = 1,
    parallel = TRUE
  )

  samples$error <- model$relative_radiance$sky_points$pred -
                   model$relative_radiance$sky_points$relative_radiance
  write_points(samples, file.path("sparse_sky_points/",
                                  gsub("tif", "csv", basename(files[i]))))

  sky <- cie_image(d, model$sun_angles, model$coef) * model$relative_radiance$zenith_dn
  names(sky) <- "above_canopy_dn"

  write_caim(sky, file.path("sky_cie", basename(files[i])), 16)
  saveRDS(model, file.path("cie_model/", gsub("tif","rds", basename(files[i]))))
}

