source("scripts/00_header.R")

# the top of the camera was pointed to the plot center
# the camera was placed in the plot border at the four cardinal points.
a <- g$internal_azimuth
valid <- !is.na(g$off_axis) & !is.na(a)
m <- valid & g$off_axis >= 0 & (a >= 315 | a <= 45)

rings <- ring_segmentation(d, 4.5)
rings[!m] <- NA

files <- dir("transmitance/", pattern = "tif", full.names = TRUE)[1:4]
ds <- c()
for (i in files) {
  gf <- read_caim(i) / 10000
  gf <- normalize_min_max(gf, 0, 1, clip = TRUE)
  ds <- rbind(ds, compute_gap_fraction(gf, rings, d, w))
}
plot(ds$zenith_mean, ds$gap_fraction)

# t <- tapply(ds$gap_fraction, ds$zenith_mean, mean)
# x <- as.numeric(names(t))
# plot(x, t)

t <- ds$gap_fraction
x <- ds$zenith_mean

# Adaptation from code by Mait Lang, 11/15/2021 ------------------
# Formula  and references to the original paper (Kuusk, 1995) can be found 
# here: https://www.sciencedirect.com/science/article/pii/S0168192317301879
result <- nls(t ~ exp(-(0.50072 + (2. / pi * sin(x) - 0.5) * (
  0.05306 + 0.08621 * eln + 1.43 * abs(0.0107 - 0.02821 * eln)
)) * lai / cos(x))
, start = list(lai = 1, eln = 1))

summary(result)

