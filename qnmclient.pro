TEMPLATE = subdirs

SUBDIRS+=src

images.path=/usr/local/share/trueos/qnmclient/pics/
images.files=pics/*.png


INSTALLS+= images
