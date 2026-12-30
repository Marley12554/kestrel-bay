extends SceneTree
# Radiance RGBE is the lat-long input format for Unreal's TextureCube importer.
func _initialize():
	for pair in [["night/sky.exr","MidtownNight"],["winter/assets/urban_street_04_hdri.exr","MidtownDay"]]:
		var im=Image.load_from_file(ProjectSettings.globalize_path("res://"+pair[0]))
		assert(im and not im.is_empty())
		print(pair[1],": ",im.get_size())
		if im.get_width()>2048: im.resize(2048,1024,Image.INTERPOLATE_BILINEAR)
		var f=FileAccess.open("res://../MergeTools/"+pair[1]+".hdr",FileAccess.WRITE)
		var w=im.get_width()
		f.store_string("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y %d +X %d\n"%[im.get_height(),w])
		var row=PackedByteArray()
		row.resize(w*4)
		var avg=0.
		for y in im.get_height():
			for x in w:
				var p=im.get_pixel(x,y)
				var m=maxf(p.r,maxf(p.g,p.b))
				avg+=p.get_luminance()
				var e=int(floor(log(maxf(m,1.e-30))/log(2.)))+1
				var s=256.*pow(2.,-e)
				row[x]=clampi(int(p.r*s),0,255)
				row[w+x]=clampi(int(p.g*s),0,255)
				row[2*w+x]=clampi(int(p.b*s),0,255)
				row[3*w+x]=128+e if m>1.e-30 else 0
			f.store_8(2)
			f.store_8(2)
			f.store_8(w>>8)
			f.store_8(w&255)
			for c in 4:
				for x in range(0,w,128):
					f.store_8(mini(w-x,128))
					f.store_buffer(row.slice(c*w+x,c*w+mini(x+128,w)))
		print("Average radiance ",avg/(w*im.get_height()))
		f.close()
	quit()
