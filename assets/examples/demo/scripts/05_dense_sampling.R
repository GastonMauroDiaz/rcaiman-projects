# Generate a new working binarization and use it for intensive sampling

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

# Segmentation for evaluating the sky masks
seg2evaluate <- healpix_segmentation(d, 4)

# Pixels were the sky masks will be evaluated
directions <- fibonacci_directions(1/3)
directions <- select_directions_in_fov(directions, extract_fov(g))
coord <- coord_from_internal_directions(directions, raw_geometry)
sampling_indices <- indices_from_coord(coord$x, coord$y_down)
sampling_indices <- rem_unselected(sampling_indices, seg2evaluate > 0)
sampling_indices <- rem_nearby_indices(sampling_indices, 1, space = "planar")

for (i in seq_along(files)) {
  r <- read_caim(files[i])$Cyan

  sky_cie <- read_caim(file.path("sky_cie/", basename(files[i])))
  ratio <- r/sky_cie
  ratio[is.na(ratio)] <- 0
  ratio[is.infinite(ratio)] <- 0

  cv <- cv_image(r) # used in the following computations

  l_thr <- thr_nbhu(ratio * 255, support_weight = 1, smooth_curve = TRUE) / 255
  h_thr <- thr_nbhu(ratio * 255, support_weight = 0, smooth_curve = TRUE) / 255

  thrs <- seq(l_thr, h_thr, length.out = 10)
  bin_list <- lapply(thrs, function(thr) {
    bin <- binarize_with_thr(r/sky_cie, thr)
    distance <- distance_to_black(bin)
    distance > 1
  })
  names(bin_list) <- paste0("thr_", round(thrs,2))
  bin <- optimize_sky_mask(
    cv,
    sampling_indices,
    seg2evaluate,
    w,
    bin_list,
    coverage_weight = 0.5,
    return = "mask"
  )

  # Dense sampling of the sky DN
  seg <- healpix_segmentation(d, 32)
  seg[!bin] <- 0
  features <- compute_features(r, seg, d, w)
  sky_points <- features[features$effective_pixel_area > 1, ]
  sky_points <- internal_directions_from_external(sky_points) %>%
    coord_from_internal_directions(., raw_geometry) %>% add_indices()
  nrow(sky_points)

  write_points(sky_points, file.path("dense_sky_points/",
                                           gsub("tif", "csv", basename(files[i]))))

}

