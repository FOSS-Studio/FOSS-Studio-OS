#include <stdio.h>
#include <stdlib.h>
#include <png.h>

int main(int argc, char *argv[]) {
    FILE *fp = fopen(argv[1], "rb");
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png_create_info_struct(png);
    png_init_io(png, fp);
    png_read_info(png, info);

    // Converte tudo pra RGB 8bit
    png_set_strip_alpha(png);
    png_set_bgr(png);
    png_set_expand(png);
    png_set_strip_16(png);
    png_read_update_info(png, info);

    int width = png_get_image_width(png, info);
    int height = png_get_image_height(png, info);

    png_bytep *rows = malloc(sizeof(png_bytep) * height);
    for (int y = 0; y < height; y++)
        rows[y] = malloc(png_get_rowbytes(png, info));
    png_read_image(png, rows);

    FILE *out = fopen("splash.h", "w");
    fprintf(out, "#define SPLASH_WIDTH %d\n", width);
    fprintf(out, "#define SPLASH_HEIGHT %d\n", height);
    fprintf(out, "static unsigned char splash_data[] = {\n");
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < (int)png_get_rowbytes(png, info); x++)
            fprintf(out, "0x%02x,", rows[y][x]);
        fprintf(out, "\n");
    }
    fprintf(out, "};\n");
    fclose(out);
    fclose(fp);
    printf("Gerado splash.h — %dx%d\n", width, height);
    return 0;
}
