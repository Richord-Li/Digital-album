/**
  ******************************************************************************
  * @file    bsp_key.c
  * @author  fire
  * @version V1.0
  * @date    2013-xx-xx
  * @brief   bmp�ļ���������ʾbmpͼƬ�͸�Һ����ͼ
  ******************************************************************************
  * @attention
  *
  * ʵ��ƽ̨:Ұ�� F103-ָ���� STM32 ������ 
  * ��̳    :http://www.firebbs.cn
  * �Ա�    :https://fire-stm32.taobao.com
  *
  ******************************************************************************
  */ 
  
#include "ff.h"
#include "./lcd/bsp_ili9341_lcd.h"
#include "./bmp/bsp_bmp.h"

#define RGB24TORGB16(R,G,B) ((unsigned short int)((((R)>>3)<<11) | (((G)>>2)<<5)	| ((B)>>3)))

BYTE pColorData[960];			/* һ�����ɫ���ݻ��� 320 * 3 = 960 */
FIL bmpfsrc, bmpfdst;
FRESULT bmpres;
BmpPixelFilter g_bmp_pixel_filter = NULL;

/* �������Ҫ��ӡbmp��ص���ʾ��Ϣ,��printfע�͵�����
 * ��Ҫ��printf()���轫���������ļ���������
 */
#define BMP_DEBUG_PRINTF(FORMAT,...)  /* disabled */	 

/* ��ӡBMP�ļ���ͷ��Ϣ�����ڵ��� */
static void showBmpHead(BITMAPFILEHEADER* pBmpHead)
{
    BMP_DEBUG_PRINTF("λͼ�ļ�ͷ:\r\n");
    BMP_DEBUG_PRINTF("�ļ���С:%ld\r\n",(*pBmpHead).bfSize);
    BMP_DEBUG_PRINTF("������:%d\r\n",(*pBmpHead).bfReserved1);
    BMP_DEBUG_PRINTF("������:%d\r\n",(*pBmpHead).bfReserved2);
    BMP_DEBUG_PRINTF("ʵ��λͼ���ݵ�ƫ���ֽ���:%ld\r\n",(*pBmpHead).bfOffBits);
		BMP_DEBUG_PRINTF("\r\n");	
}

/* ��ӡBMP�ļ���ͷ��Ϣ�����ڵ��� */
static void showBmpInforHead(tagBITMAPINFOHEADER* pBmpInforHead)
{
    BMP_DEBUG_PRINTF("λͼ��Ϣͷ:\r\n");
    BMP_DEBUG_PRINTF("�ṹ��ĳ���:%ld\r\n",(*pBmpInforHead).biSize);
    BMP_DEBUG_PRINTF("λͼ��:%ld\r\n",(*pBmpInforHead).biWidth);
    BMP_DEBUG_PRINTF("λͼ��:%ld\r\n",(*pBmpInforHead).biHeight);
    BMP_DEBUG_PRINTF("biPlanesƽ����:%d\r\n",(*pBmpInforHead).biPlanes);
    BMP_DEBUG_PRINTF("biBitCount������ɫλ��:%d\r\n",(*pBmpInforHead).biBitCount);
    BMP_DEBUG_PRINTF("ѹ����ʽ:%ld\r\n",(*pBmpInforHead).biCompression);
    BMP_DEBUG_PRINTF("biSizeImageʵ��λͼ����ռ�õ��ֽ���:%ld\r\n",(*pBmpInforHead).biSizeImage);
    BMP_DEBUG_PRINTF("X����ֱ���:%ld\r\n",(*pBmpInforHead).biXPelsPerMeter);
    BMP_DEBUG_PRINTF("Y����ֱ���:%ld\r\n",(*pBmpInforHead).biYPelsPerMeter);
    BMP_DEBUG_PRINTF("ʹ�õ���ɫ��:%ld\r\n",(*pBmpInforHead).biClrUsed);
    BMP_DEBUG_PRINTF("��Ҫ��ɫ��:%ld\r\n",(*pBmpInforHead).biClrImportant);
		BMP_DEBUG_PRINTF("\r\n");
}





/**
 * @brief  ����ILI9341�Ľ�ȡBMPͼƬ
 * @param  x ����ɨ��ģʽ1�½�ȡ��������X���� 
 * @param  y ����ɨ��ģʽ1�½�ȡ��������Y���� 
 * @param  pic_name ��BMP��ŵ�ȫ·��
 * @retval ��
 */
void LCD_Show_BMP ( uint16_t x, uint16_t y, char * pic_name )
{
	int i, j, k;
	int width, height, l_width;
	int bpp_bytes;
	int offset_x, offset_y;

	BYTE red,green,blue;
	BITMAPFILEHEADER bitHead;
	BITMAPINFOHEADER bitInfoHead;
	WORD fileType;

	unsigned int read_num;

	bmpres = f_open( &bmpfsrc , (char *)pic_name, FA_OPEN_EXISTING | FA_READ);	
/*-------------------------------------------------------------------------------------------------------*/
	if(bmpres == FR_OK)
	{
		BMP_DEBUG_PRINTF("���ļ��ɹ�\r\n");

		/* ��ȡ�ļ�ͷ��Ϣ  �����ֽ�*/         
		f_read(&bmpfsrc,&fileType,sizeof(WORD),&read_num);     

		/* �ж��ǲ���bmp�ļ� "BM"*/
		if(fileType != 0x4d42)
		{
			BMP_DEBUG_PRINTF("�ⲻ��һ�� .bmp �ļ�!\r\n");
			return;
		}
		else
		{
			BMP_DEBUG_PRINTF("����һ�� .bmp �ļ�\r\n");	
		}        

		/* ��ȡBMP�ļ�ͷ��Ϣ*/
		f_read(&bmpfsrc,&bitHead,sizeof(tagBITMAPFILEHEADER),&read_num);        
		showBmpHead(&bitHead);

		/* ��ȡλͼ��Ϣͷ��Ϣ */
		f_read(&bmpfsrc,&bitInfoHead,sizeof(BITMAPINFOHEADER),&read_num);        
		showBmpInforHead(&bitInfoHead);
	}    
	else
	{
		BMP_DEBUG_PRINTF("���ļ�ʧ��!������룺bmpres = %d \r\n",bmpres);
		return;
	}    
/*-------------------------------------------------------------------------------------------------------*/
	width = bitInfoHead.biWidth;
	height = bitInfoHead.biHeight;
	bpp_bytes = bitInfoHead.biBitCount / 8;

	/* center image on screen when smaller than display */
	offset_x = (width  < 240) ? ((240 - width)  / 2) : 0;
	offset_y = (height < 320) ? ((320 - height) / 2) : 0;

	/* ����λͼ��ʵ�ʿ��Ȳ�ȷ����Ϊ32�ı���	*/
	l_width = WIDTHBYTES(width* bitInfoHead.biBitCount);	

	if(l_width > 960)
	{
		BMP_DEBUG_PRINTF("\n ��ͼƬ̫���޷���Һ��������ʾ (<=320)\n");
		return;
	}
	
	
	/* ��һ��ͼƬ��С�Ĵ���*/
	ILI9341_OpenWindow(x + offset_x, y + offset_y, width, height);
	ILI9341_Write_Cmd (CMD_SetPixel ); 

	
	/* �ж��Ƿ���24bit���ɫͼ */
	if( bitInfoHead.biBitCount >= 24 )
	{
		for ( i = 0; i < height; i ++ )
		{
			/*���ļ��ĺ������BMP�ļ���ԭʼͼ����Ϊ���½ǵ����Ͻ�*/
      f_lseek ( & bmpfsrc, bitHead .bfOffBits + ( height - i - 1 ) * l_width );	
			
			/* ��ȡһ��bmp�����ݵ�����pColorData���� */
			f_read ( & bmpfsrc, pColorData, l_width, & read_num );				

			for(j=0; j<width; j++) 											   //һ����Ч��Ϣ
			{
				k = j * bpp_bytes;																 //һ���е�K�����ص����
				red = pColorData[k+2];
				green = pColorData[k+1];
				blue = 	pColorData[k];
				if (g_bmp_pixel_filter)
					g_bmp_pixel_filter(&red, &green, &blue);
				ILI9341_Write_Data ( RGB24TORGB16 ( red, green, blue ) ); //д��LCD-GRAM
			}            			
		}        		
	}    	
	else 
	{        
		BMP_DEBUG_PRINTF("�ⲻ��һ��24λ���ɫBMP�ļ���");
		return ;
	}
	
	f_close(&bmpfsrc);  
  
}


/**
 * @brief  Display BMP with zoom and pan (nearest-neighbor scaling)
 * @param  x       : LCD X start
 * @param  y       : LCD Y start
 * @param  pic_name: BMP file path
 * @param  zoom    : scale factor (0.25 ~ 4.0)
 * @param  pan_x   : source pixel X for viewport left edge
 * @param  pan_y   : source pixel Y for viewport top edge
 * @retval None
 */
void LCD_Show_BMP_Zoom ( uint16_t x, uint16_t y, char * pic_name,
                         float zoom, int16_t pan_x, int16_t pan_y )
{
	FRESULT res;
	int width, height, l_width;
	int bpp;
	int bpp_bytes;
	BYTE red, green, blue;
	BITMAPFILEHEADER bitHead;
	BITMAPINFOHEADER bitInfoHead;
	WORD fileType;
	unsigned int read_num;
	int out_y, out_x;
	float src_x_f, src_y_f;
	int src_x_i, src_y_i;
	int bmp_row, last_bmp_row;
	int k;

	res = f_open(&bmpfsrc, pic_name, FA_OPEN_EXISTING | FA_READ);
	if (res != FR_OK) return;

	f_read(&bmpfsrc, &fileType, sizeof(WORD), &read_num);
	if (fileType != 0x4d42) {
		f_close(&bmpfsrc);
		return;
	}

	f_read(&bmpfsrc, &bitHead, sizeof(tagBITMAPFILEHEADER), &read_num);
	f_read(&bmpfsrc, &bitInfoHead, sizeof(BITMAPINFOHEADER), &read_num);

	width  = bitInfoHead.biWidth;
	height = bitInfoHead.biHeight;
	bpp    = bitInfoHead.biBitCount;
	bpp_bytes = bpp / 8;

	if (bpp < 24) {
		f_close(&bmpfsrc);
		return;
	}

	l_width = WIDTHBYTES(width * bpp);

	ILI9341_OpenWindow(x, y, 240, 320);
	ILI9341_Write_Cmd(CMD_SetPixel);

	last_bmp_row = -1;

	for (out_y = 0; out_y < 320; out_y++) {
		src_y_f = (float)pan_y + (float)out_y / zoom;
		if (src_y_f >= 0.0f) src_y_i = (int)(src_y_f + 0.5f);
		else                 src_y_i = (int)(src_y_f - 0.5f);

		if (src_y_i < 0 || src_y_i >= height) {
			for (out_x = 0; out_x < 240; out_x++)
				ILI9341_Write_Data(0x0000);
			continue;
		}

		/* BMP: bottom-to-top */
		bmp_row = height - 1 - src_y_i;

		if (bmp_row != last_bmp_row) {
			f_lseek(&bmpfsrc, bitHead.bfOffBits + (DWORD)bmp_row * l_width);
			f_read(&bmpfsrc, pColorData, l_width, &read_num);
			last_bmp_row = bmp_row;
		}

		for (out_x = 0; out_x < 240; out_x++) {
			src_x_f = (float)pan_x + (float)out_x / zoom;
			if (src_x_f >= 0.0f) src_x_i = (int)(src_x_f + 0.5f);
			else                 src_x_i = (int)(src_x_f - 0.5f);

			if (src_x_i < 0 || src_x_i >= width) {
				ILI9341_Write_Data(0x0000);
			} else {
				k = src_x_i * bpp_bytes;
				red   = pColorData[k + 2];
				green = pColorData[k + 1];
				blue  = pColorData[k];
				if (g_bmp_pixel_filter)
					g_bmp_pixel_filter(&red, &green, &blue);
				ILI9341_Write_Data(RGB24TORGB16(red, green, blue));
			}
		}
	}

	f_close(&bmpfsrc);
}




/**
 * @brief  ����ILI9341�Ľ�ȡBMPͼƬ
 * @param  x ����ȡ��������X���� 
 * @param  y ����ȡ��������Y���� 
 * @param  Width ���������
 * @param  Height ������߶� 
 * @retval ��
  *   �ò���Ϊ����ֵ֮һ��
  *     @arg 0 :��ͼ�ɹ�
  *     @arg -1 :��ͼʧ��
 */
int Screen_Shot( uint16_t x, uint16_t y, uint16_t Width, uint16_t Height, char * filename)
{
	/* bmp  �ļ�ͷ 54���ֽ� */
	unsigned char header[54] =
	{
		0x42, 0x4d, 0, 0, 0, 0, 
		0, 0, 0, 0, 54, 0, 
		0, 0, 40,0, 0, 0, 
		0, 0, 0, 0, 0, 0, 
		0, 0, 1, 0, 24, 0, 
		0, 0, 0, 0, 0, 0, 
		0, 0, 0, 0, 0, 
		0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 
		0, 0, 0
	};
	
	int i;
	int j;
	long file_size;     
	long width;
	long height;
	unsigned char r,g,b;	
	unsigned int mybw;
	unsigned int read_data;
	char kk[4]={0,0,0,0};
	
	uint8_t ucAlign;//
	
	
	/* ��*�� +������ֽ� + ͷ����Ϣ */
	file_size = (long)Width * (long)Height * 3 + Height*(Width%4) + 54;		

	/* �ļ���С 4���ֽ� */
	header[2] = (unsigned char)(file_size &0x000000ff);
	header[3] = (file_size >> 8) & 0x000000ff;
	header[4] = (file_size >> 16) & 0x000000ff;
	header[5] = (file_size >> 24) & 0x000000ff;
	
	/* λͼ�� 4���ֽ� */
	width=Width;	
	header[18] = width & 0x000000ff;
	header[19] = (width >> 8) &0x000000ff;
	header[20] = (width >> 16) &0x000000ff;
	header[21] = (width >> 24) &0x000000ff;
	
	/* λͼ�� 4���ֽ� */
	height = Height;
	header[22] = height &0x000000ff;
	header[23] = (height >> 8) &0x000000ff;
	header[24] = (height >> 16) &0x000000ff;
	header[25] = (height >> 24) &0x000000ff;
		
	/* �½�һ���ļ� */
	bmpres = f_open( &bmpfsrc , (char*)filename, FA_CREATE_ALWAYS | FA_WRITE );
	
	/* �½��ļ�֮��Ҫ�ȹر��ٴ򿪲���д�� */
	f_close(&bmpfsrc);
		
	bmpres = f_open( &bmpfsrc , (char*)filename,  FA_OPEN_EXISTING | FA_WRITE);

	if ( bmpres == FR_OK )
	{    
		/* ��Ԥ�ȶ���õ�bmpͷ����Ϣд���ļ����� */
		bmpres = f_write(&bmpfsrc, header,sizeof(unsigned char)*54, &mybw);		
			
		ucAlign = Width % 4;
		
		for(i=0; i<Height; i++)					
		{
			for(j=0; j<Width; j++)  
			{					
				read_data = ILI9341_GetPointPixel ( x + j, y + Height - 1 - i );					
				
				r =  GETR_FROM_RGB16(read_data);
				g =  GETG_FROM_RGB16(read_data);
				b =  GETB_FROM_RGB16(read_data);

				bmpres = f_write(&bmpfsrc, &b,sizeof(unsigned char), &mybw);
				bmpres = f_write(&bmpfsrc, &g,sizeof(unsigned char), &mybw);
				bmpres = f_write(&bmpfsrc, &r,sizeof(unsigned char), &mybw);
			}
				
			if( ucAlign )				/* �������4�ֽڶ��� */
				bmpres = f_write ( & bmpfsrc, kk, sizeof(unsigned char) * ( ucAlign ), & mybw );

		}/* ������� */

		f_close(&bmpfsrc); 
		
		return 0;
		
	}	
	else/* ����ʧ�� */
		return -1;

}

