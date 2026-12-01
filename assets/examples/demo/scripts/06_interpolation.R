# Triangulate the dense sample and blend the interpolated surface with the CIE
# model. Calculate transmitance and generate a final binarization.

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
  sky_points <- read_points(file.path("dense_sky_points/",
                                      gsub("tif", "csv", basename(files[i]))))

  # Prepare interpolation
  fov <- extract_fov(g)
  query_directions <- fibonacci_directions(1)
  query_directions <- select_directions_in_fov(query_directions, fov)
  query_directions <- external_directions_from_internal(query_directions)

  # Interpolate without blending
  interpolated <- triangulate_spherical(
    sky_points,
    query_directions,
    col_id = "max"
  )
  # interpolated <- coord_from_internal_directions(interpolated, raw_geometry)
  # plot(interpolate_planar(interpolated, "max", r,  search_radius = 10))

  # Get complementary values for blending
  query_directions <- coord_from_internal_directions(query_directions, raw_geometry) %>%
    add_indices()
  query_directions <- extract_dn(sky_cie, query_directions, use_window = FALSE)

  # Interpolate and blend
  blended <- interpolate_spherical(
    interpolated,
    query_directions,
    col_id = "max",
    filling_source = "above_canopy_dn",
    filling_weight = 0.01,
    min_dist = 1,
    rule = "all",
    search_radius = 20
  )

  sky <- interpolate_planar(blended, "max", r,  search_radius = 10)
  names(sky) <- "above_canopy_dn"

  ratio <- r / sky
  write_caim(ratio * 10000, file.path("transmitance", basename(files[i])), 16)

  write_caim(sky, file.path("final_sky", basename(files[i])), 16)
  write_bin(binarize_with_thr(ratio, 0.5), path = file.path("final_bin/", basename(files[i])))
}

