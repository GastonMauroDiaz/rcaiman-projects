# Processing demo

This demo contains one RAW photograph taken with the same camera as the example
image in **rcaiman**. It uses the band, geometry and radiometry specifications
bundled with that package, so no instrument calibration is needed for this demo.

1. Open **Collection graph...** to explore the project structure. Select
   collections to inspect their connections.
2. Click **Extract** to generate the sensor TIFF and metadata sidecar from the
   photograph in `raw_files/`.
3. Open the numbered scripts in `scripts/` in R or RStudio, with the project
   folder as the working directory. Work through scripts `01` to `06` in order,
   reading the comments and running them section by section.
4. Return to rcaiman-projects between steps to inspect the images, masks and
   points as they are generated. Use the collection graph to follow how the
   results relate to one another.
