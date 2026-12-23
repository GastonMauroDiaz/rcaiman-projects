# Generate a new working binarization with the transmitance calculated
# with the sky CIE

source("scripts/00_header.R")

files <- dir("img_l1/", pattern = "tif", full.names = TRUE)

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
  r <- read_caim(files[i])

  ratio <- read_caim(file.path("transmitance", basename(files[i])))

  .fun <- function(x, ...) {
    x <- sample(x, min(length(x), 500))
    thr_isodata(x)
  }
  thr <- apply_by_direction(
    ratio,
    g,
    fibonacci_directions(5),
    !is.na(g$off_axis),
    fun = .fun,
    w = w,
    fov = 40
  )
  .fix <- function(r, z, x) {
    w <- z / 90
    x * w + r * (1 - w)
  }
  thr <- .fix(thr$v1, g$off_axis, 
              quantile(thr$v1[g$off_axis < 40 & g$off_axis > 15], 0.99))

  # Alternative sky masks
  l <- seq(1, 1.5, length.out = 10)
  bin_list <- lapply(l, function(s) {
    bin <- binarize_with_thr(ratio,  thr * s)
    distance <- distance_to_black(bin)
    distance > 1
  })
  names(bin_list) <- paste0("s_", round(l, 2))

  # Select the best an export it
  cv <- cv_image(r) # used in the following computations
  bin <- optimize_sky_mask(
    cv,
    sampling_indices,
    seg2evaluate,
    w,
    bin_list,
    coverage_weight = 0.5,
    return = "mask"
  )

  write_bin(bin, path = file.path("2nd_bin/", basename(files[i])))
}

