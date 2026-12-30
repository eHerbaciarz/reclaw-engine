/* ReClaw on the Dreamcast: the parts of FreeType that TrueType fonts need
 * (FT_CONFIG_MODULES_H). The readers of ten other kinds of fonts were 0.2 MB. */
FT_USE_MODULE( FT_Module_Class, autofit_module_class )
FT_USE_MODULE( FT_Driver_ClassRec, tt_driver_class )
FT_USE_MODULE( FT_Module_Class, sfnt_module_class )
FT_USE_MODULE( FT_Renderer_Class, ft_smooth_renderer_class )
FT_USE_MODULE( FT_Renderer_Class, ft_raster1_renderer_class )
