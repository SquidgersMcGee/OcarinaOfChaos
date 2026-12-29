#ifndef SURVIVORS_BANC_H
#define SURVIVORS_BANC_H

// entries added to the Banc's Actors; 0: no model lines, out_banc removed; -1: failed, out_banc removed, msg says why
int survivors_banc_build(const char *zsdic_pack, const char *template_banc, const char *actors_txt, const char *out_banc, char *msg, int msgn);

#endif
