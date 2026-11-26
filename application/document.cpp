#include "platform.h"
#include "document.h"
#include "impact.h"
#include "application.h"
#include "acme/filesystem/filesystem/file_context.h"


namespace app_simple_application
{


   document::document()
   {

   }


   document::~document()
   {

   }


   bool document::on_new_document()
   {

      ::file::path path;
      
      ::pointer < ::app_simple_application::application > papp = application();
      
      path = papp->m_pathApplicationText;

      //const_char_pointer pszPath = path.c_str();
      
      try
      {

         file()->get_lines(m_straLine, path);
         
      }
      catch(...)
      {
       
      }


      if (m_straLine.is_empty())
      {
         
         try
         {
            
            //file()->get_lines(m_straLine, "document://application/app-simple/application/application.txt");
             file()->get_lines(m_straLine, "cloud-app://application.txt");
            
         }
         catch (...)
         {
         
            
         }

      }

         


      return true;
      //return ::user::document::on_new_document();

   }


   bool document::on_open_document(const ::payload & payloadFile)
   {

      impact * pimpact = get_typed_impact < impact >();

      if(pimpact == NULL)
      {

         return true;

      }

      return true;

   }


#ifdef _DEBUG


   ::i64 document::increment_reference_count()
   {

      return  ::user::document::increment_reference_count();

   }


   ::i64 document::decrement_reference_count()
   {

      return  ::user::document::decrement_reference_count();

   }


#endif


} // namespace app_simple_application



