// Fill out your copyright notice in the Description page of Project Settings.


#include "Announcement.h"


#include "ShooterUITheme.h"

void UAnnouncement::NativeConstruct()
{
	Super::NativeConstruct();
	FShooterUITheme::ApplyToTree(this);
}
