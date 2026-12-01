require(rcaiman.registry)
path <- "sensor_data/DSCN4803.tif"
metadata <- read.delim(gsub("tif", "tsv", path))
sensor_data <- read_caim(path)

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
m <- !is.na(ig$off_axis)
w <- area_weight_image(ig, raw_geometry)

# Read and preprocess the image
caim <- split_cfa(sensor_data, cfa_pattern = cygm$cfa_pattern)
caim
r <- caim$Cyan
ff <- trend_surface_image(r, raw_radiometry$parameters[[metadata$aperture]]$Cyan, m = m)
r <- apply_flat_field(r, ff)

# Binarize the image
query_directions <- fibonacci_directions(5)
thr <- apply_by_direction(r, ig, query_directions, m, w = w,
                          fun = thr_isodata)
bin <- binarize_with_thr(r, thr$v1)

# Fast sky model
m <- d$zenith <= 90
seg <- equal_area_segmentation(d, 1000)
seg[!bin] <- 0
plot(seg)
features <- compute_features(distance_to_black(bin), seg, d, w)
samples <- features[c("zenith", "azimuth")]
coord_from_directions(samples, raw_geometry)
reproject_points(directions)


sky <- sky_via_local_models(d, samples, "Blue", conicity = 0.3,
                            spacing_deg = 15, spacing_px = 3, m = m)


co <- compute_canopy_openness(bin, d, w)
com <- complementary_gradients(map_spectral_bands(caim, cygm$spectral_mapping))

m[is.na(m)] <- FALSE
m <- m & !is.na(com$yellow_blue)
plot(m)

yellow_blue <- com$yellow_blue[m]
area_weight <- w[m]

i <- order(yellow_blue)
sorted_color <- yellow_blue[i]
sorted_weight <- area_weight[i]

cumulative_angular_fraction <-
  cumsum(sorted_weight) / sum(sorted_weight)

target <- 1 - co
position <- which(cumulative_angular_fraction >= target)[1]
thr_color <- sorted_color[position]

bin_color <- binarize_with_thr(com$yellow_blue, thr_color)
plot(bin_color)
plot(!bin_color & bin)

mem_color <- fuzzy_threshold(com$yellow_blue, thr_color, 0.5)
plot(1 - mem_color)
mem_brightness <- fuzzy_threshold(r, mean(thr$v1[m]), 500)
plot(mem_brightness)



plot((1 - mem_color) * mem_brightness)

suspected_sunlit_canopy <- min(1 - mem_color, mem_brightness)
plot(suspected_sunlit_canopy)
possible_dark_sky <- min(mem_color, 1 - mem_brightness)
plot(possible_dark_sky)

suspected_sunlit_canopy <- min(1 - mem_color, mem_brightness)

mem <- fuzzy_threshold(r, thr$v1, scale = 5 / log(3))
plot(mem)

# Prepare input arguments
plot(bin)

foo <- fuzzy_threshold(r, thr$v1, (1 - com$yellow_blue) * 10)
plot(binarize_with_thr(foo, 0.9))
plot(foo)


plot(com)
