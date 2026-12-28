#include "platform.h"
#include "application.h"
#include "render.h"
#include "impact.h"
#include <math.h>
#include "aura/graphics/draw2d/graphics.h"
#include "aura/graphics/draw2d/graphics_pointer.h"
#include "aura/graphics/draw2d/draw2d.h"
#include "aura/graphics/draw2d/domain.h"
#include "aura/graphics/draw2d/pen.h"
#include "aura/graphics/write_text/font.h"
#include "aura/graphics/image/context.h"
#include "aura/graphics/image/load_image.h"
#include "aura/graphics/image/load_options.h"
#include "berg/user/user/impact.h"



CLASS_DECL_ACME ::color::color dk_red(); // <3 tbs


namespace app_simple_drawing
{


   void render::_001OnDraw1Through3(::draw2d::graphics_pointer& pdraw2dgraphics)
   {

      if (m_iDrawing == 3)
      {

         if (!m_bImage1Load)
         {

            m_bImage1Load = true;

            auto λOnImageLoaded = [this](::image::load_image* ploadimage)
               {

                  auto pimage1 = ploadimage->get_image();

                  information() << "drawing3 image: load returned, ok=" << ::is_ok(pimage1);

                  if (::is_ok(pimage1))
                  {

                     ::pointer<::image::image> pimage2;

                     constructø(pimage2);

                     information() << "drawing3 image: copying decoded image";

                     pimage2->copy_from(pimage1);

                     m_pimage1 = pimage1;

                     if (::is_set(pimage2))
                     {

                        {

                           auto pszImageStage = "mapping grayscale image";
                           information() << "drawing3 image: " << pszImageStage;

                           auto ppixmapImage2 = pimage2->map();

                           pszImageStage = "converting image to grayscale";
                           information() << "drawing3 image: " << pszImageStage;

                           ppixmapImage2->transform(e_image_grayscale);

                        }

                        pimage2->set_ok_flag();

                        m_pimage2 = pimage2;

                        m_pimpact->set_need_redraw();

                        m_pimpact->post_redraw();

                        information() << "drawing3 image: ready, redraw posted";

                     }

                  }



               };

            m_pimpact->post_loaded_image("matter://pat1.jpg", λOnImageLoaded);


            //::cast<::draw2d::domain> pdraw2ddomain = m_pimpact->draw2d_domain();

            //m_papplication->fork([this, pdraw2ddomain]()
            //{

            //  information() << "drawing3 image: loading matter://pat1.jpg";

            //   ::image::load_options loadoptions;
            //   loadoptions.draw2d_domain = pdraw2ddomain;
            //   loadoptions.functionaLoaded.add([this](::image::load_image * ploadimage)
            //      {

            //         auto pimage1 = ploadimage->get_image();

            //         information() << "drawing3 image: load returned, ok=" << ::is_ok(pimage1);

            //         if (::is_ok(pimage1))
            //         {

            //            ::pointer<::image::image> pimage2;

            //            constructø(pimage2);

            //            information() << "drawing3 image: copying decoded image";

            //            pimage2->copy_from(pimage1);

            //            m_pimage1 = pimage1;

            //            if (::is_set(pimage2))
            //            {

            //               {

            //                  auto pszImageStage = "mapping grayscale image";
            //                  information() << "drawing3 image: " << pszImageStage;

            //                  auto ppixmapImage2 = pimage2->map();

            //                  pszImageStage = "converting image to grayscale";
            //                  information() << "drawing3 image: " << pszImageStage;

            //                  ppixmapImage2->transform(e_image_grayscale);

            //               }

            //               m_pimage2 = pimage2;

            //               pimage2->set_ok_flag();

            //               m_pimpact->set_need_redraw();

            //               m_pimpact->post_redraw();

            //               information() << "drawing3 image: ready, redraw posted";

            //            }

            //         }



            //      } );

            //   image()->get_image("matter://pat1.jpg", loadoptions);

            //});

         }

      }

      i32_rectangle rectangle;

      int iSize = minimum(m_rectangle.width(), m_rectangle.height());

      iSize = iSize * 3 / 4;

      rectangle.set_size(iSize, iSize);

      rectangle.Align(e_align_center, m_rectangle);

      rectangle.offset_x(-iSize / 5 * 3);

      rectangle.offset_x(iSize / 5 * m_iDrawing);

      ::f64_size size(0., 0.);

      bool bDrawText = true;

      string strTitle;

      auto psystem = system();

      auto pdraw2d = psystem->draw2d();

      auto pwritetext = pdraw2d->write_text();

      auto pfont1 = pwritetext->create_font();

      auto pfont2 = pwritetext->create_font();

      string strFontFamily = get_font();

      if (bDrawText)
      {

         // If it is going to draw text, it needs to create the fonts and measure the text size.

         pfont1->create_font(strFontFamily, 100_px, e_font_weight_bold);

         pdraw2dgraphics->set(pfont1);

         strTitle = get_app()->m_textSimple.as_text();

         if (strTitle.is_empty())
         {

            strTitle = get_app()->m_textMainTitle.as_text();

         }

         size = pdraw2dgraphics->get_text_extent(strTitle);

         if (!size.is_empty())
         {

            int iHeight = rectangle.height();

            ::f64 dMaxDimension = size.maximum();

            if (m_iDrawing == 1)
            {

               auto fontsize = ::write_text::font_size(iHeight * 80.0 / dMaxDimension, ::e_unit_pixel);

               pfont2->create_font(strFontFamily, fontsize, e_font_weight_bold);

            }
            else
            {

               auto fontsize = ::write_text::font_size(iHeight * 160.0 / dMaxDimension, ::e_unit_pixel);

               pfont2->create_font(strFontFamily, fontsize, e_font_weight_bold);

            }

         }

         pdraw2dgraphics->set(pfont2);

         size = pdraw2dgraphics->get_text_extent(strTitle);

      }

      auto echeckSimple = get_app()->m_checkSimple.echeck();

      {

         // Draw the circle with a gradient or pattern brush, depending on the drawing mode and loaded images.

         auto ppenEllipse = createø < ::draw2d::pen >();

         if (echeckSimple.is_checked())
         {

            ppenEllipse->create_null();

         }
         else
         {

            ppenEllipse->create_solid(4.0, argb(255, 50, 180, 255));

         }

         auto pbrushEllipse = createø < ::draw2d::brush >();

         if (m_iDrawing == 3 && m_pimage1.ok())
         {

            pbrushEllipse->CreatePatternBrush(m_pimage1);

         }
         else
         {

            if (get_app()->m_checkSimple.is_checked())
            {

               pbrushEllipse->create_solid(argb(255, 255, 255, 200));

            }
            else
            {

               pbrushEllipse->CreateLinearGradientBrush(rectangle.top_left(), rectangle.bottom_right(), argb(255, 255, 255, 200), argb(255, 255, 125, 100));

            }

         }

         pdraw2dgraphics->set(ppenEllipse);

         pdraw2dgraphics->set(pbrushEllipse);

         //pdraw2dgraphics->draw_ellipse(rectangle);

         //pdraw2dgraphics->fill_ellipse(rectangle);

         pdraw2dgraphics->ellipse(rectangle);

      }

      {

         // Draw the text with a gradient or solid brush, depending on the drawing mode and loaded images.

         ::i32_rectangle rectangleText;

         rectangleText.set_size(size);

         rectangleText.inflate(10, 10);

         rectangleText.Align(e_align_center, rectangle);

         pdraw2dgraphics->set_alpha_mode(::draw2d::e_alpha_mode_blend);

         auto pbrushText = createø < ::draw2d::brush >();

         if (m_iDrawing == 1)
         {

            pbrushText->create_solid(m_hlsText);

         }
         else if (m_iDrawing == 3)
         {

            if (get_app()->m_checkSimple.is_checked())
            {

               pbrushText->create_solid(m_hlsText);

            }
            else
            {

               if (m_pimage2.ok())
               {

                  pbrushText->CreatePatternBrush(m_pimage2);

               }
               else
               {

                  pbrushText->create_solid(m_hlsText);

               }

            }

         }
         else
         {

            if (get_app()->m_checkSimple.is_checked())
            {

               pbrushText->create_solid(m_hlsText);

            }
            else
            {

               pbrushText->CreateLinearGradientBrush(rectangleText.top_left(), rectangleText.bottom_right(), m_hlsText, argb(255, 255, 255, 200));

            }

         }

         pdraw2dgraphics->set(pbrushText);

         if (bDrawText)
         {

            pdraw2dgraphics->draw_text(strTitle, rectangleText, e_align_center);

         }

      }

   }


} // namespace simple_drawing



