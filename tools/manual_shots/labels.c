#include "felucca_web.c"
static void run(double ms){ uint32_t n=(uint32_t)(ms*44.1), k; for(k=0;k<n;k+=128) web_render(128); }
int main(void){ web_nor_erase(); web_boot(); run(2000); song.sel=0;
 for(int m=0;m<(int)NELEM(MACHINES);m++){ machine_set(&trk[0],(uint32_t)m); run(50);
  printf("== %s\n", MACHINES[m].pill);
  for(uint32_t p=0;p<NPAGES;p++){ if(!page_visible(p)) continue; const page_t *pg=&PAGES[p];
   if(pg->scope==SC_TRK||pg->scope==SC_GLOBAL||pg->fam==FAM_SEQ) continue;
   printf("  %-10s:", pg->title);
   for(int s=0;s<4;s++){ int16_t *v; const param_desc_t *d=page_desc(pg,s,&v); printf(" %-6s", d?d->label:"-"); }
   printf("\n"); } }
 printf("== globals/FX track\n");
 for(uint32_t p=0;p<NPAGES;p++){ const page_t *pg=&PAGES[p]; if(pg->scope!=SC_GLOBAL) continue; printf("  %-10s fxt%d:", pg->title,pg->fxt); for(int s=0;s<4;s++){ int16_t *v; const param_desc_t *d=page_desc(pg,s,&v); printf(" %-6s", d?d->label:"-"); } printf("\n"); }
}
