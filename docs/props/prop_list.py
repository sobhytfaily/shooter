# Which props react. Mesh name (as in MilitaryPolygon/Models, the part before the doubled name) -> settings.
#   pieces  into how many it breaks (0 = it only falls over)      hits   shots until it breaks
#   light   how far a shot throws it (1 = a cardboard box)         kick   walking into it knocks it over
B = dict
PROPS = {
    # break
    'SM_Prop_Rubbish_Bottle_01': B(pieces=6, hits=1, light=1.2, kick=True),
    'SM_Prop_Rubbish_Bottle_02': B(pieces=6, hits=1, light=1.2, kick=True),
    'SM_Prop_Vase_01': B(pieces=10, hits=1, light=0.8, kick=False),
    'SM_Prop_Vase_02': B(pieces=11, hits=1, light=0.8, kick=False),
    'SM_Prop_Vase_05': B(pieces=11, hits=1, light=0.8, kick=False),
    'SM_Prop_ClayJar_04': B(pieces=12, hits=1, light=0.6, kick=False),
    'SM_Prop_ClayJar_03': B(pieces=14, hits=3, light=0.5, kick=False),
    'SM_Prop_ClayJar_01': B(pieces=14, hits=3, light=0.5, kick=False),
    'SM_Prop_Electronics_Tv_01': B(pieces=9, hits=1, light=0.5, kick=False),
    'SM_Prop_Electronics_Tv_02': B(pieces=9, hits=1, light=0.5, kick=False),
    'SM_Prop_Electronics_Tv_03': B(pieces=9, hits=1, light=0.5, kick=False),
    'SM_Prop_Electronics_Tv_04': B(pieces=9, hits=1, light=0.5, kick=False),
    'SM_Prop_Electronics_Tv_05': B(pieces=10, hits=1, light=0.5, kick=False),
    'SM_Prop_TV_01': B(pieces=9, hits=1, light=0.5, kick=False),
    'SM_Prop_Lamp_01': B(pieces=7, hits=1, light=0.9, kick=False),
    'SM_Prop_Radio_01': B(pieces=6, hits=1, light=0.9, kick=False),
    'SM_Item_Laptop_01': B(pieces=5, hits=1, light=0.9, kick=False),
    # fall over
    'SM_Item_Can_01': B(pieces=0, hits=0, light=1.6, kick=True),
    'SM_Prop_Cone_01': B(pieces=0, hits=0, light=1.0, kick=True),
    'SM_Prop_Chair_01': B(pieces=0, hits=0, light=0.7, kick=True),
    'SM_Prop_Chair_02': B(pieces=0, hits=0, light=0.7, kick=True),
    'SM_Prop_Chair_03': B(pieces=0, hits=0, light=0.7, kick=True),
    'SM_Prop_Chair_Folding_01': B(pieces=0, hits=0, light=0.8, kick=True),
    'SM_Prop_Chair_Plastic_01': B(pieces=0, hits=0, light=0.9, kick=True),
    'SM_Prop_Stool_01': B(pieces=0, hits=0, light=0.8, kick=True),
    'SM_Prop_GasCan_01': B(pieces=0, hits=0, light=0.8, kick=True),
    'SM_Prop_CardboardBox_01': B(pieces=0, hits=0, light=1.0, kick=True),
    'SM_Prop_CardboardBox_03': B(pieces=0, hits=0, light=1.0, kick=True),
    'SM_Prop_Cardboard_Box_04': B(pieces=0, hits=0, light=1.0, kick=True),
    'SM_Prop_Cardboard_Box_05': B(pieces=0, hits=0, light=0.9, kick=True),
    'SM_Prop_Cardboard_Box_06': B(pieces=0, hits=0, light=1.0, kick=True),
    'SM_Prop_Rubbish_Bag_01': B(pieces=0, hits=0, light=0.6, kick=True),
    'SM_Prop_Rubbish_Bag_02': B(pieces=0, hits=0, light=0.6, kick=True),
    'SM_Prop_Book_01': B(pieces=0, hits=0, light=1.1, kick=True),
    'SM_Prop_Shoes_01': B(pieces=0, hits=0, light=1.2, kick=True),
    'SM_Prop_TeaPot_01': B(pieces=0, hits=0, light=1.1, kick=True),
    'SM_Prop_Gold_Cup_01': B(pieces=0, hits=0, light=1.2, kick=True),
    'SM_Prop_Gold_Cup_02': B(pieces=0, hits=0, light=1.2, kick=True),
    # small work lights in the hangar (the big road lights stay put)
    'SM_Prop_Light_Portable_01': B(pieces=0, hits=0, light=0.8, kick=True),
}
OUT = '/Game/BluePrints/Props'
def source(name): return '/Game/MilitaryPolygon/Models/%s_%s' % (name, name)
