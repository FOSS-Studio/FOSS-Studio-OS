// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// A imagem de abertura: splash.h e gerado por tools/png2header a partir de
// system/splash.png (tools/build.sh, passo "Splash").
#include "splash_data.h"

#include "splash.h"

const SplashImage& splash_image() {
    static const SplashImage img = {splash_data, SPLASH_WIDTH, SPLASH_HEIGHT};
    return img;
}
