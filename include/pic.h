#ifndef PIC_H
#define PIC_H

void pic_remap(void);
void pic_send_eoi(unsigned char irq);
void irq_set_mask(unsigned char irq_line);
void irq_clear_mask(unsigned char irq_line);

#endif
