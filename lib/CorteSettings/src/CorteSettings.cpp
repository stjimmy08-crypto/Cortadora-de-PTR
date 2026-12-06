#include "CorteSettings.h"
#include <Preferences.h>

Settings cfg;

#define LF(k) k = p.getFloat(#k, k)
#define LB(k) k = p.getBool(#k, k)
#define SF(k) p.putFloat(#k, k)
#define SB(k) p.putBool(#k, k)

void Settings::load() {
  Preferences p;
  p.begin("corte", true);
  LF(stepsMm); LF(stepsDeg); LF(vX); LF(aX); LF(vY); LF(aY); LF(minX); LF(maxX);
  LB(invX); LB(invY); LB(invEn);
  LB(homeXEn); LB(homeYEn); LB(homeDirPosX); LB(homeDirPosY); LB(invEndstop);
  LF(homeFastX); LF(homeSlowX); LF(backoffX); LF(offsetX);
  LF(homeFastY); LF(homeSlowY); LF(backoffY); LF(offsetY);
  LB(requireHome);
  p.end();
}

void Settings::save() {
  Preferences p;
  p.begin("corte", false);
  SF(stepsMm); SF(stepsDeg); SF(vX); SF(aX); SF(vY); SF(aY); SF(minX); SF(maxX);
  SB(invX); SB(invY); SB(invEn);
  SB(homeXEn); SB(homeYEn); SB(homeDirPosX); SB(homeDirPosY); SB(invEndstop);
  SF(homeFastX); SF(homeSlowX); SF(backoffX); SF(offsetX);
  SF(homeFastY); SF(homeSlowY); SF(backoffY); SF(offsetY);
  SB(requireHome);
  p.end();
}
